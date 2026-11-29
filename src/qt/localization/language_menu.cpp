/**
 * @file
 * @brief Stable locale choices and immediate language selection.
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

#include "language_menu.hpp"
#include "text.hpp"
#include "translated_widgets.hpp"

#include <QActionGroup>
#include <QFileDialog>
#include <QMessageBox>
#include <QPointer>

#include <algorithm>

namespace wiola::gui {
namespace {

class QtLanguagePackDialogs final : public LanguagePackDialogs {
public:
    QString import_file(QWidget& parent) override
    {
        return QFileDialog::getOpenFileName(&parent, Text::tr("Import language pack"), {},
            Text::tr("Qt translation catalogs (*.qm)"));
    }

    QString export_file(QWidget& parent) override
    {
        return QFileDialog::getSaveFileName(&parent, Text::tr("Export translation template"),
            "wiola_template.ts", Text::tr("Qt translation sources (*.ts)"));
    }

    bool confirm_remove(QWidget& parent, const QString& name) override
    {
        return QMessageBox::question(&parent, Text::tr("Remove language pack"),
                   Text::tr(
                       "Remove %1? If it is selected, Wiola first switches to a bundled language."
                   )
                       .arg(name),
                   QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes;
    }

    void show_error(QWidget& parent, LanguageError error) override
    {
        QMessageBox::warning(&parent, Text::tr("Language pack"),
            language_pack_error_message(error));
    }
};

} // namespace

QString language_pack_error_message(LanguageError error)
{
    switch (error) {
    case LanguageError::catalog:
        return Text::tr(
            "This is not a readable Qt translation catalog with a supported target language. "
            "Create a .qm file from Wiola's translation template using Qt Linguist."
        );
    case LanguageError::too_large:
        return Text::tr("The language pack exceeds the %1 MiB size limit.")
            .arg(max_language_catalog_bytes / (1024 * 1024));
    case LanguageError::duplicate:
        return Text::tr(
            "A pack with this file name is already installed. Select it and use Replace "
            "selected pack, or give the new pack a different file name."
        );
    case LanguageError::not_installed:
        return Text::tr(
            "Choose an installed language pack. Bundled languages cannot be replaced or removed."
        );
    case LanguageError::language_mismatch:
        return Text::tr(
            "The replacement has a different target language. Import it as a separate pack."
        );
    case LanguageError::settings:
        return Text::tr("Could not save the language choice. The selected pack was not removed.");
    default:
        return Text::tr(
            "Could not read, save or remove the language file. Check that the file exists "
            "and that its folder is writable."
        );
    }
}

void add_language_menu(QMenu& view, std::shared_ptr<Localization> localization,
    std::function<void(LanguageError)> failed, std::shared_ptr<LanguagePackDialogs> dialogs)
{
    if (!dialogs)
        dialogs = std::make_shared<QtLanguagePackDialogs>();

    auto* menu = view.addMenu(QString{});
    menu->setObjectName("languageMenu");
    Text::bind(*menu, &QMenu::setTitle, [] { return Text::tr("Language"); });
    auto* choices = new QActionGroup{menu};
    choices->setExclusive(true);
    auto* divider = menu->addSeparator();
    const QPointer<QMenu> retained{menu};
    const auto selected = [localization] {
        return std::ranges::any_of(localization->catalogs(), [&](const auto& catalog) {
            return catalog.installed() && catalog.key() == localization->requested();
        });
    };

    auto* import = add_translated_action(*menu, [] { return Text::tr("Import language..."); });
    import->setObjectName("importLanguagePack");
    auto* replace =
        add_translated_action(*menu, [] { return Text::tr("Replace selected pack..."); });
    replace->setObjectName("replaceLanguagePack");
    auto* remove = add_translated_action(*menu, [] { return Text::tr("Remove selected pack..."); });
    remove->setObjectName("removeLanguagePack");
    auto* export_template =
        add_translated_action(*menu, [] { return Text::tr("Export translation template..."); });
    export_template->setObjectName("exportLanguageTemplate");

    const auto refresh = [choices, localization, selected, replace, remove] {
        for (auto* item : choices->actions())
            item->setChecked(item->data().toString() == localization->requested());

        replace->setEnabled(selected());
        remove->setEnabled(selected());
    };
    const auto rebuild = [menu, choices, divider, localization, refresh] {
        qDeleteAll(choices->actions());
        auto* system = new QAction{choices};
        Text::bind(*system, &QAction::setText, [] { return Text::tr("System language"); });
        system->setData(QString{});
        choices->addAction(system);
        menu->insertAction(divider, system);

        for (const auto& catalog : localization->catalogs()) {
            auto* item = new QAction{QString{catalog.native_name}.replace('&', "&&"), choices};
            item->setData(catalog.key());
            choices->addAction(item);
            menu->insertAction(divider, item);
        }

        for (auto* item : choices->actions())
            item->setCheckable(true);

        refresh();
    };
    rebuild();
    QObject::connect(localization.get(), &Localization::catalogs_changed, menu, rebuild);
    QObject::connect(localization.get(), &Localization::changed, menu, refresh);
    QObject::connect(choices, &QActionGroup::triggered, menu,
        [localization, refresh, failed](QAction* item) {
            const auto error = localization->select(item->data().toString());
            refresh();

            if (error != LanguageError::none && failed)
                failed(error);
        });

    QObject::connect(import, &QAction::triggered, menu, [localization, retained, dialogs, failed] {
        const auto source = dialogs->import_file(*retained);

        if (!retained || source.isEmpty())
            return;

        const auto installed = localization->install_pack(source);

        if (const auto* error = std::get_if<LanguageError>(&installed))
            dialogs->show_error(*retained, *error);
        else if (const auto error =
                     localization->select(std::get<LanguageCatalog>(installed).key());
            error != LanguageError::none && failed)
            failed(error);
    });
    QObject::connect(replace, &QAction::triggered, menu, [localization, retained, dialogs] {
        const auto id = localization->requested();
        const auto source = dialogs->import_file(*retained);

        if (!retained || source.isEmpty())
            return;

        const auto installed = localization->install_pack(source, id);

        if (const auto* error = std::get_if<LanguageError>(&installed))
            dialogs->show_error(*retained, *error);
    });
    QObject::connect(remove, &QAction::triggered, menu, [localization, retained, dialogs] {
        const auto id = localization->requested();
        const auto found = std::ranges::find(localization->catalogs(), id, &LanguageCatalog::id);

        if (found == localization->catalogs().end())
            return;

        const auto name = found->native_name;

        if (!dialogs->confirm_remove(*retained, name) || !retained)
            return;

        if (const auto error = localization->remove_pack(id); error != LanguageError::none)
            dialogs->show_error(*retained, error);
    });
    QObject::connect(export_template, &QAction::triggered, menu, [localization, retained, dialogs] {
        const auto destination = dialogs->export_file(*retained);

        if (!retained || destination.isEmpty())
            return;

        if (const auto error = localization->export_template(destination);
            error != LanguageError::none)
            dialogs->show_error(*retained, error);
    });
}

} // namespace wiola::gui
