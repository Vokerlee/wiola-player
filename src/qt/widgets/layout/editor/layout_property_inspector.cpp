/**
 * @file
 * @brief Interactive palette, hierarchy, and inspector for button layouts.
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

#include "layout_property_inspector.hpp"

#include <qt/localization/translated_widgets.hpp>

#include <QFormLayout>
#include <QStringList>

namespace wiola::gui {

LayoutPropertyInspector::LayoutPropertyInspector(QWidget* parent)
    : QWidget{parent}
{
    title_ = new QLineEdit{this};
    title_->setObjectName("layoutComponentTitle");
    Text::bind(*title_, &QWidget::setAccessibleName,
        [] { return Text::tr("Layout component title"); });

    width_ = new QSpinBox{this};
    width_->setObjectName("layoutComponentWidth");
    width_->setRange(0, 4096);
    Text::bind(*width_, &QSpinBox::setSpecialValueText, [] { return Text::tr("Automatic"); });

    action_ = new QComboBox{this};
    action_->setObjectName("layoutComponentAction");

    for (const auto& entry : action_descriptors())
        action_->addItem(entry.label, entry.key);

    orientation_ = new QComboBox{this};
    orientation_->setObjectName("layoutComponentOrientation");
    orientation_->addItem(Text::tr("Horizontal"), static_cast<int>(Qt::Horizontal));
    orientation_->addItem(Text::tr("Vertical"), static_cast<int>(Qt::Vertical));
    orientation_->addItem(Text::tr("Automatic"), 0);

    alignment_ = new QComboBox{this};
    alignment_->setObjectName("layoutRowAlignment");
    alignment_->addItem(Text::tr("Automatic"), 0);
    alignment_->addItem(Text::tr("Left"), static_cast<int>(Qt::AlignLeft));
    alignment_->addItem(Text::tr("Center"), static_cast<int>(Qt::AlignHCenter));
    alignment_->addItem(Text::tr("Right"), static_cast<int>(Qt::AlignRight));

    columns_ = new QSpinBox{this};
    columns_->setObjectName("layoutGridColumns");
    columns_->setRange(1, 32);

    sizes_ = new QLineEdit{this};
    sizes_->setObjectName("layoutSplitterSizes");
    Text::bind(*sizes_, &QLineEdit::setPlaceholderText,
        [] { return Text::tr("Automatic, or one positive weight per pane"); });
    sizes_->setMaxLength(256);

    error_ = new QLabel{this};
    error_->setObjectName("layoutPropertyError");
    error_->setWordWrap(true);
    Text::bind(*error_, &QWidget::setAccessibleName,
        [] { return Text::tr("Layout property error"); });

    auto* form = new QFormLayout{this};
    form->setRowWrapPolicy(QFormLayout::WrapAllRows);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    add_translated_row(*form, *title_, [] { return Text::tr("Title"); });
    add_translated_row(*form, *width_, [] { return Text::tr("Fixed width"); });
    add_translated_row(*form, *action_, [] { return Text::tr("Action"); });
    add_translated_row(*form, *orientation_, [] { return Text::tr("Orientation"); });
    add_translated_row(*form, *alignment_, [] { return Text::tr("Alignment"); });
    add_translated_row(*form, *columns_, [] { return Text::tr("Grid columns"); });
    add_translated_row(*form, *sizes_, [] { return Text::tr("Splitter weights"); });
    form->addRow(error_);

    Text::on_change(*this, [this] {
        const QSignalBlocker action{action_}, orientation{orientation_}, alignment{alignment_};
        int index = 0;

        for (const auto& descriptor : action_descriptors())
            action_->setItemText(index++, Text::tr(descriptor.label));

        orientation_->setItemText(0, Text::tr("Horizontal"));
        orientation_->setItemText(1, Text::tr("Vertical"));
        orientation_->setItemText(2, Text::tr("Automatic"));
        alignment_->setItemText(0, Text::tr("Automatic"));
        alignment_->setItemText(1, Text::tr("Left"));
        alignment_->setItemText(2, Text::tr("Center"));
        alignment_->setItemText(3, Text::tr("Right"));
    });

    const auto changed = [this] {
        if (!updating_ && observer_)
            observer_();
    };
    connect(title_, &QLineEdit::editingFinished, this, changed);
    connect(width_, &QSpinBox::editingFinished, this, changed);
    connect(action_, &QComboBox::activated, this, [changed](int) { changed(); });
    connect(orientation_, &QComboBox::activated, this, [changed](int) { changed(); });
    connect(alignment_, &QComboBox::activated, this, [changed](int) { changed(); });
    connect(columns_, &QSpinBox::editingFinished, this, changed);
    connect(sizes_, &QLineEdit::editingFinished, this, changed);
}

void LayoutPropertyInspector::show_node(const LayoutNode* node)
{
    updating_ = true;
    error_->clear();
    title_->setEnabled(node);
    width_->setEnabled(node);
    action_->setEnabled(node && node->kind == LayoutComponentKind::button && !node->view);

    const auto show_field = [this](QWidget* field, bool visible) {
        auto* form = qobject_cast<QFormLayout*>(layout());
        form->labelForField(field)->setVisible(visible);
        field->setVisible(visible);
    };
    show_field(action_, node && node->kind == LayoutComponentKind::button);

    const bool splitter = node && node->kind == LayoutComponentKind::splitter;
    show_field(orientation_, splitter);
    show_field(sizes_, splitter);
    show_field(columns_, node && node->kind == LayoutComponentKind::grid);
    show_field(alignment_, node && node->kind == LayoutComponentKind::row);
    alignment_->setEnabled(node && node->kind == LayoutComponentKind::row);
    alignment_->setCurrentIndex(
        alignment_->findData(node && node->alignment ? static_cast<int>(*node->alignment) : 0)
    );
    orientation_->setEnabled(splitter);
    sizes_->setEnabled(splitter);
    columns_->setEnabled(node && node->kind == LayoutComponentKind::grid);
    title_->setText(node ? node->title : QString{});
    width_->setValue(node ? node->width.value_or(0) : 0);
    action_->setCurrentIndex(action_->findData(
        action_name(node ? node->action.value_or(PlayerAction::count) : PlayerAction::count)
    ));
    orientation_->setCurrentIndex(
        orientation_->findData(node && node->orientation ? static_cast<int>(*node->orientation) : 0)
    );
    columns_->setValue(node ? node->columns.value_or(1) : 1);

    QStringList weights;

    if (node)
        for (const auto value : node->sizes)
            weights.append(QString::number(value));

    sizes_->setText(weights.join(", "));
    updating_ = false;
}

std::optional<LayoutNode> LayoutPropertyInspector::configuration(const LayoutNode& original)
{
    auto result = original;
    result.title = title_->text();
    result.width =
        width_->value() == 0 ? std::optional<int>{} : std::optional<int>{width_->value()};

    if (result.kind == LayoutComponentKind::button && !result.view)
        result.action = parse_action(action_->currentData().toString());

    if (result.kind == LayoutComponentKind::row) {
        const int alignment = alignment_->currentData().toInt();
        result.alignment = alignment == 0
            ? std::optional<Qt::AlignmentFlag>{}
            : std::optional<Qt::AlignmentFlag>{static_cast<Qt::AlignmentFlag>(alignment)};
    }

    if (result.kind == LayoutComponentKind::splitter) {
        const auto orientation = orientation_->currentData().toInt();
        result.orientation = orientation == 0
            ? std::optional<Qt::Orientation>{}
            : std::optional<Qt::Orientation>{static_cast<Qt::Orientation>(orientation)};
        result.sizes.clear();

        if (!sizes_->text().trimmed().isEmpty())
            for (const auto& part : sizes_->text().split(',')) {
                bool valid = false;
                const auto value = part.trimmed().toInt(&valid);

                if (!valid || value < 1 || value > 4096) {
                    error_->setText(Text::tr(
                        "Use positive splitter weights from 1 to 4096, separated by commas"
                    ));
                    sizes_->setAccessibleDescription(error_->text());

                    return {};
                }

                result.sizes.push_back(value);
            }

        if (!result.sizes.empty() && result.sizes.size() != result.children.size()) {
            error_->setText(Text::tr("Provide exactly one splitter weight per pane"));
            sizes_->setAccessibleDescription(error_->text());

            return {};
        }
    }

    if (result.kind == LayoutComponentKind::grid)
        result.columns = columns_->value();

    error_->clear();
    sizes_->setAccessibleDescription({});

    return result;
}

} // namespace wiola::gui
