/**
 * @file
 * @brief Named equalizer preset selection and management.
 * @author Roman Glaz
 * @copyright (c) 2026, <vokerlee@gmail.com>
 *
 * Wiola is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * Wiola is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Wiola. If not, see <http://www.gnu.org/licenses/>.
 */

#include "preset_browser.hpp"

#include <qt/localization/text.hpp>
#include <wiola/qt/storage/equalizer_preset_file.hpp>

#include <QAbstractItemView>
#include <QAction>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPointer>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <exception>
#include <utility>

namespace wiola::gui {

namespace {

constexpr int identity_role = Qt::UserRole + 2;

constexpr int genre_role = Qt::UserRole + 1;

QString genre_name(app::EqualizerGenre genre)
{
    switch (genre) {
    case app::EqualizerGenre::pop:
        return Text::tr("Pop");
    case app::EqualizerGenre::rock:
        return Text::tr("Rock");
    case app::EqualizerGenre::metal:
        return Text::tr("Metal");
    case app::EqualizerGenre::hip_hop:
        return Text::tr("Hip-hop");
    case app::EqualizerGenre::electronic:
        return Text::tr("Electronic");
    case app::EqualizerGenre::dance:
        return Text::tr("Dance");
    case app::EqualizerGenre::jazz:
        return Text::tr("Jazz");
    case app::EqualizerGenre::classical:
        return Text::tr("Classical");
    case app::EqualizerGenre::acoustic:
        return Text::tr("Acoustic");
    case app::EqualizerGenre::soul:
        return Text::tr("R&B / Soul");
    case app::EqualizerGenre::reggae:
        return Text::tr("Reggae");
    case app::EqualizerGenre::ambient:
        return Text::tr("Ambient");
    }
    return {};
}

} // namespace

EqualizerPresetBrowser::EqualizerPresetBrowser(app::EqualizerControl& control,
    app::PlayerControl::Handle player, QWidget* parent)
    : QWidget{parent}
    , control_{control}
    , player_{std::move(player)}
    , details_{new QDialog{this}}
    , presets_{new QComboBox{this}}
    , name_{new QLineEdit{this}}
    , saved_{new QListWidget{this}}
    , move_up_{Text::make<QPushButton>(this, [] { return Text::tr("Move up"); })}
    , move_down_{Text::make<QPushButton>(this, [] { return Text::tr("Move down"); })}
    , rename_{Text::make<QPushButton>(this, [] { return Text::tr("Rename"); })}
    , remove_{Text::make<QPushButton>(this, [] { return Text::tr("Delete preset"); })}
{
    presets_->setObjectName("equalizerPresets");
    saved_->setObjectName("equalizerSavedPresetList");
    saved_->setProperty("appearanceRole", "presetList");
    move_up_->setObjectName("equalizerMovePresetUp");
    move_down_->setObjectName("equalizerMovePresetDown");
    saved_->setDragDropMode(QAbstractItemView::InternalMove);
    saved_->setDefaultDropAction(Qt::MoveAction);
    Text::bind(*saved_, &QWidget::setAccessibleName, [] { return Text::tr("Saved presets"); });
    name_->setObjectName("equalizerPresetName");
    rename_->setObjectName("equalizerRenamePreset");
    remove_->setObjectName("equalizerDeletePreset");
    presets_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    presets_->setMinimumContentsLength(12);
    name_->setMaxLength(80);
    Text::bind(*presets_, &QWidget::setToolTip, [] {
        return Text::tr("Genre presets are starting points. Adjust any band or use Undo. "
                        "Tone controls, other channels and listening options are kept.");
    });
    Text::bind(*name_, &QLineEdit::setPlaceholderText, [] { return Text::tr("Name this sound…"); });
    auto* layout = new QVBoxLayout{this};
    layout->setContentsMargins(0, 0, 0, 0);
    auto* picker = new QHBoxLayout;
    picker->addWidget(presets_, 1);
    auto* save_as = Text::make<QPushButton>(this, [] { return Text::tr("Save as…"); });
    save_as->setObjectName("equalizerSavePresetAs");
    auto* manage = Text::make<QPushButton>(this, [] { return Text::tr("Saved presets"); });
    manage->setObjectName("equalizerManagePresets");
    picker->addWidget(save_as);
    picker->addWidget(manage);
    layout->addLayout(picker);
    details_->setObjectName("equalizerPresetDetails");
    Text::bind(*details_, &QWidget::setWindowTitle, [] { return Text::tr("Saved presets"); });
    auto* editing = new QVBoxLayout{details_};
    auto* hint = Text::make<QLabel>(details_,
        [] { return Text::tr("Drag to reorder. Select a preset to rename or delete."); });
    hint->setWordWrap(true);
    editing->addWidget(hint);
    editing->addWidget(saved_, 1);
    auto* ordering = new QHBoxLayout;
    ordering->addWidget(move_up_);
    ordering->addWidget(move_down_);
    ordering->addStretch();
    ordering->addWidget(remove_);
    editing->addLayout(ordering);
    auto* naming = new QHBoxLayout;
    naming->addWidget(name_, 1);
    auto* save = Text::make<QPushButton>(this, [] { return Text::tr("Save current sound"); });
    save->setObjectName("equalizerSavePreset");
    naming->addWidget(rename_);
    naming->addWidget(save);
    editing->addLayout(naming);
    auto* operations = new QHBoxLayout;
    auto* import = Text::make<QPushButton>(this, [] { return Text::tr("Import…"); });
    auto* export_preset = Text::make<QPushButton>(this, [] { return Text::tr("Export…"); });
    import->setObjectName("equalizerImportPreset");
    export_preset->setObjectName("equalizerExportPreset");
    operations->addWidget(import);
    operations->addWidget(export_preset);
    connect(import, &QPushButton::clicked, this, &EqualizerPresetBrowser::import_file);
    connect(export_preset, &QPushButton::clicked, this, &EqualizerPresetBrowser::export_file);
    operations->addStretch();
    auto* close = new QDialogButtonBox{QDialogButtonBox::Close, details_};
    operations->addWidget(close);
    editing->addLayout(operations);
    connect(close, &QDialogButtonBox::rejected, details_, &QDialog::hide);
    connect(manage, &QPushButton::clicked, this, [this] {
        details_->show();
        details_->raise();
    });
    connect(save_as, &QPushButton::clicked, this, [this] {
        details_->show();
        details_->raise();
        name_->clear();
        name_->setFocus();
    });
    connect(presets_, &QComboBox::activated, this, &EqualizerPresetBrowser::load);
    auto* popup = presets_->view();
    popup->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(popup, &QWidget::customContextMenuRequested, this,
        &EqualizerPresetBrowser::show_context_menu);
    connect(saved_, &QListWidget::currentRowChanged, this, [this] {
        name_->setText(QString::fromStdString(managed_name()));
        refresh_management_actions();
    });
    connect(move_up_, &QPushButton::clicked, this, [this] { move_selected(-1); });
    connect(move_down_, &QPushButton::clicked, this, [this] { move_selected(1); });
    connect(saved_->model(), &QAbstractItemModel::rowsMoved, this,
        [this](const QModelIndex&, int first, int, const QModelIndex&, int destination) {
            const auto row = destination > first ? destination - 1 : destination;
            const app::EqualizerPresetId id{
                saved_->item(row)->data(identity_role).toString().toStdString()};
            const bool accepted = reorder(id, static_cast<std::size_t>(row));
            // Persist now; rebuild only after the native view has finished its drop.
            QTimer::singleShot(0, this, [this, accepted] { report(accepted); });
        });
    connect(save, &QPushButton::clicked, this, &EqualizerPresetBrowser::save);
    connect(name_, &QLineEdit::returnPressed, this, &EqualizerPresetBrowser::save);
    connect(rename_, &QPushButton::clicked, this, &EqualizerPresetBrowser::rename);
    connect(remove_, &QPushButton::clicked, this, &EqualizerPresetBrowser::remove);
    Text::bind(*save, &QWidget::setToolTip, [] {
        return Text::tr("Save a new named preset. Existing names are kept; choose a different name "
                        "to make a copy.");
    });
    Text::on_change(*this, [this] { refresh(); });
    save_as->setEnabled(control_.presets() != nullptr);
    manage->setEnabled(control_.presets() != nullptr);
    refresh();
}

void EqualizerPresetBrowser::hideEvent(QHideEvent* event)
{
    details_->hide();
    QWidget::hideEvent(event);
}

std::string EqualizerPresetBrowser::selected_name() const
{
    return presets_->currentData().toString().toStdString();
}

void EqualizerPresetBrowser::refresh()
{
    const auto selected = presets_->currentData().toString();
    const QSignalBlocker block{presets_};
    presets_->clear();
    presets_->addItem(Text::tr("Custom sound"));
    presets_->addItem(Text::tr("Flat"));
    presets_->setItemData(1, QStringLiteral("builtin:flat"), identity_role);
    const auto route = control_.program();
    int current_index = route.count == 0 ? 1 : 0;
    for (const auto& genre : app::genre_equalizer_presets()) {
        presets_->addItem(genre_name(genre.genre));
        const auto index = presets_->count() - 1;
        presets_->setItemData(index, static_cast<int>(genre.genre), genre_role);
        const auto catalog = app::builtin_equalizer_presets();
        const auto builtin = std::ranges::find(catalog, std::optional{genre.genre},
            &app::BuiltinEqualizerPreset::genre);
        presets_->setItemData(index, QString::fromStdString(builtin->id.value), identity_role);
        if (genre.matches(route))
            current_index = index;
    }
    if (const auto* library = control_.presets()) {
        for (const auto& preset : library->values()) {
            auto label = QString::fromStdString(preset.name);
            if (preset.mode)
                label += Text::tr(" (separate channels)");
            presets_->addItem(label, QString::fromStdString(preset.name));
        }
    }
    const auto index = presets_->findData(selected);
    const auto* library = control_.presets();
    const auto* saved_preset = library ? library->find(selected.toStdString()) : nullptr;
    const auto& current =
        control_.workspace().modes[static_cast<std::size_t>(control_.mode())].program();
    const bool matches = saved_preset && *saved_preset->program == current;
    if (matches && index >= 0)
        current_index = index;
    presets_->setCurrentIndex(current_index);
    refresh_library();
}

void EqualizerPresetBrowser::load(int index)
{
    if (index == 0)
        return;
    const QPointer<EqualizerPresetBrowser> alive{this};
    try {
        const auto* library = control_.presets();
        const auto* preset = library ? library->find(selected_name()) : nullptr;
        if (preset) {
            static_cast<void>(select_managed(preset->name));
            name_->setText(QString::fromStdString(preset->name));
        }
        if (preset && !preset->supports(control_.mode())) {
            emit message(Text::tr(
                "This preset is for a different channel layout. The current sound is kept."
            ));
            return;
        }
        bool accepted;
        const app::EqualizerPresetId builtin{
            presets_->itemData(index, identity_role).toString().toStdString()};
        if (!builtin.value.empty()) {
            auto* player = player_.get();
            const auto result = player
                ? player->apply_preset(builtin, app::preset_editor_scope(control_))
                : app::ControlResult{app::ControlError::unavailable};
            if (!alive)
                return;
            const auto* effect = std::get_if<app::ControlEffect>(&result);
            accepted = effect != nullptr;
            if (effect && effect->durability == app::ControlDurability::failed) {
                emit changed();
                if (!alive)
                    return;
                emit message(
                    Text::tr("The sound changed but could not be saved. You can still use Undo.")
                );
                return;
            }
        } else {
            accepted = preset && control_.load_preset(*preset->program);
        }
        if (!accepted) {
            emit message(Text::tr("Could not apply this preset. The current sound is kept."));
            return;
        }
        emit changed();
        if (alive)
            refresh();
    } catch (const std::exception&) {
        if (!alive)
            return;
        emit changed();
        if (!alive)
            return;
        emit message(Text::tr("The sound changed but could not be saved. You can still use Undo."));
    }
}

void EqualizerPresetBrowser::refresh_library()
{
    const auto previous_name = managed_name();
    const auto previous_id = managed_id();
    auto selected = previous_name;
    if (selected.empty())
        selected = selected_name();
    const auto previous_row = saved_->currentRow();
    const QSignalBlocker block{saved_};
    saved_->clear();
    if (const auto* library = control_.presets()) {
        for (const auto& preset : library->values()) {
            auto* item = new QListWidgetItem{QString::fromStdString(preset.name), saved_};
            item->setData(Qt::UserRole, QString::fromStdString(preset.name));
            item->setData(identity_role, QString::fromStdString(preset.id.value));
        }
    }
    if (!select_managed(previous_id) && !select_managed(selected) && saved_->count() > 0)
        saved_->setCurrentRow(std::clamp(previous_row, 0, saved_->count() - 1));
    if (managed_name() != previous_name)
        name_->setText(QString::fromStdString(managed_name()));
    refresh_management_actions();
}

app::EqualizerPresetId EqualizerPresetBrowser::managed_id() const
{
    const auto* item = saved_->currentItem();
    return {item ? item->data(identity_role).toString().toStdString() : std::string{}};
}

std::string EqualizerPresetBrowser::managed_name() const
{
    const auto* library = control_.presets();
    const auto* preset = library ? library->find(managed_id()) : nullptr;
    return preset ? preset->name : std::string{};
}

bool EqualizerPresetBrowser::select_managed(const app::EqualizerPresetId& id)
{
    for (int row = 0; row < saved_->count(); ++row) {
        if (saved_->item(row)->data(identity_role).toString().toStdString() == id.value) {
            saved_->setCurrentRow(row);
            return true;
        }
    }
    return false;
}

bool EqualizerPresetBrowser::select_managed(const std::string& name)
{
    for (int row = 0; row < saved_->count(); ++row) {
        if (saved_->item(row)->data(Qt::UserRole).toString().toStdString() == name) {
            saved_->setCurrentRow(row);
            return true;
        }
    }
    return false;
}

void EqualizerPresetBrowser::refresh_management_actions()
{
    const bool selected = saved_->currentRow() >= 0;
    rename_->setEnabled(selected);
    remove_->setEnabled(selected);
    move_up_->setEnabled(selected && saved_->currentRow() > 0);
    move_down_->setEnabled(selected && saved_->currentRow() + 1 < saved_->count());
}

void EqualizerPresetBrowser::move_selected(int offset)
{
    const auto row = saved_->currentRow() + offset;
    if (row >= 0 && row < saved_->count())
        report(reorder(managed_id(), static_cast<std::size_t>(row)));
}

bool EqualizerPresetBrowser::reorder(const app::EqualizerPresetId& id, std::size_t position)
{
    if (auto* library = control_.presets()) {
        try {
            return library->move(id, position);
        } catch (const std::exception&) {
            return false;
        }
    }
    return false;
}

void EqualizerPresetBrowser::show_context_menu(const QPoint& position)
{
    auto* view = presets_->view();
    const auto index = view->indexAt(position);
    const auto name = index.data(Qt::UserRole).toString().toStdString();
    const auto* library = control_.presets();
    const auto* preset = library ? library->find(name) : nullptr;
    if (!preset)
        return;

    const auto id = preset->id;
    auto* menu = new QMenu{presets_};
    menu->setObjectName("equalizerPresetMenu");
    menu->setAttribute(Qt::WA_DeleteOnClose);
    const auto add = [&](const QString& text, const char* key, auto command) {
        auto* action = menu->addAction(text);
        action->setObjectName(key);
        connect(action, &QAction::triggered, this, [this, id, command] {
            if (select_managed(id))
                command();
        });
        return action;
    };
    const auto row = preset - library->values().data();
    add(Text::tr("Move up"), "presetMoveUp", [this] { move_selected(-1); })->setEnabled(row > 0);
    add(Text::tr("Move down"), "presetMoveDown", [this] {
        move_selected(1);
    })->setEnabled(static_cast<std::size_t>(row + 1) < library->values().size());
    menu->addSeparator();
    add(Text::tr("Delete preset"), "presetRemove", [this] { remove(); });
    menu->popup(view->viewport()->mapToGlobal(position));
}

void EqualizerPresetBrowser::report(bool accepted)
{
    refresh();
    emit message(accepted
            ? Text::tr("Preset library saved.")
            : Text::tr(
                  "Could not save this preset. Use a unique name; the previous library is kept."
              ));
}

void EqualizerPresetBrowser::save()
{
    auto* library = control_.presets();
    if (!library)
        return;
    const auto mode = control_.mode();
    const auto& comparison = control_.workspace().modes[static_cast<std::size_t>(mode)];
    const auto named = name_->text().trimmed();
    try {
        const bool accepted = library->save({.name = named.toStdString(),
            .mode = comparison.program().independent ? std::optional{mode} : std::nullopt,
            .program = comparison.versions[comparison.active]});
        report(accepted);
        if (accepted) {
            presets_->setCurrentIndex(presets_->findData(named));
            static_cast<void>(select_managed(named.toStdString()));
            refresh();
        }
    } catch (const std::exception&) {
        report(false);
    }
}

void EqualizerPresetBrowser::rename()
{
    if (auto* library = control_.presets()) {
        const auto named = name_->text().trimmed();
        try {
            const auto original = managed_name();
            const bool was_selected = original == selected_name();
            const bool accepted = library->rename(managed_id(), named.toStdString());
            report(accepted);
            if (accepted) {
                if (was_selected)
                    presets_->setCurrentIndex(presets_->findData(named));
                static_cast<void>(select_managed(named.toStdString()));
                refresh();
            }
        } catch (const std::exception&) {
            report(false);
        }
    }
}

void EqualizerPresetBrowser::remove()
{
    if (auto* library = control_.presets()) {
        try {
            report(library->remove(managed_id()));
        } catch (const std::exception&) {
            report(false);
        }
    }
}

void EqualizerPresetBrowser::import_file()
{
    auto* library = control_.presets();
    if (!library)
        return;
    const auto path = QFileDialog::getOpenFileName(this, Text::tr("Import EQ preset"), {},
        Text::tr("EQ presets (*.wiola-eq.json *.json)"));
    if (path.isEmpty())
        return;
    try {
        auto preset = platform::qt::EqualizerPresetFile::read(path, control_.max_band_gain());
        if (!preset) {
            emit message(Text::tr(
                "This file is not a supported EQ preset. Your sound and saved presets are kept."
            ));
            return;
        }
        const bool accepted = library->save(std::move(*preset));
        report(accepted);
        if (accepted) {
            emit message(Text::tr("Preset imported. Choose it from the list to listen; playback "
                                  "settings are unchanged."));
        }
    } catch (const std::exception&) {
        report(false);
    }
}

void EqualizerPresetBrowser::export_file()
{
    const auto* library = control_.presets();
    const auto* preset = library ? library->find(managed_id()) : nullptr;
    if (!preset) {
        emit message(Text::tr("Select a saved preset to export."));
        return;
    }
    // Own the value across the file dialog's nested event loop.
    const auto snapshot = *preset;
    const auto path = QFileDialog::getSaveFileName(this, Text::tr("Export EQ preset"),
        QStringLiteral("preset.wiola-eq.json"), Text::tr("EQ presets (*.wiola-eq.json *.json)"));
    if (path.isEmpty())
        return;
    try {
        const bool accepted =
            platform::qt::EqualizerPresetFile::write(path, snapshot, control_.max_band_gain());
        emit message(accepted
                ? Text::tr("Preset exported.")
                : Text::tr("Could not export this preset. Choose a writable location."));
    } catch (const std::exception&) {
        emit message(Text::tr("Could not export this preset. Choose a writable location."));
    }
}

} // namespace wiola::gui
