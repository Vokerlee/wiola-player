/**
 * @file
 * @brief Explicit metadata conflict review and resolution controls.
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

#include "metadata_conflict_panel.hpp"

#include <qt/localization/text.hpp>

#include <QFormLayout>
#include <QVBoxLayout>

namespace wiola::gui {

MetadataConflictPanel::MetadataConflictPanel(QWidget* parent)
    : QWidget{parent}
{
    setObjectName("metadataConflictPanel");

    description_ = new QLabel{this};
    description_->setObjectName("metadataConflictDescription");
    description_->setWordWrap(true);

    reload_ = Text::make<QPushButton>(this, [] { return Text::tr("Reload embedded"); });
    reload_->setObjectName("reloadEmbeddedMetadata");
    Text::bind(*reload_, &QWidget::setAccessibleName,
        [] { return Text::tr("Reload embedded metadata and discard application overrides"); });

    keep_ = Text::make<QPushButton>(this, [] { return Text::tr("Keep application values"); });
    keep_->setObjectName("keepApplicationMetadata");
    Text::bind(*keep_, &QWidget::setAccessibleName,
        [] { return Text::tr("Keep current application values"); });

    merge_ = Text::make<QPushButton>(this, [] { return Text::tr("Merge edited fields"); });
    merge_->setObjectName("mergeMetadataFields");
    Text::bind(*merge_, &QWidget::setAccessibleName,
        [] { return Text::tr("Merge edited fields into current records"); });

    review_ = Text::make<QPushButton>(this, [] { return Text::tr("Review current values"); });
    review_->setObjectName("reviewMetadataConflict");
    Text::bind(*review_, &QWidget::setAccessibleName,
        [] { return Text::tr("Review current values before overwrite"); });

    overwrite_ = Text::make<QPushButton>(this, [] { return Text::tr("Overwrite"); });
    overwrite_->setObjectName("overwriteMetadataConflict");
    Text::bind(*overwrite_, &QWidget::setAccessibleName,
        [] { return Text::tr("Overwrite current values after review"); });

    auto* commands = new QFormLayout;
    commands->setRowWrapPolicy(QFormLayout::WrapLongRows);
    commands->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    commands->addRow(reload_, keep_);
    commands->addRow(merge_, review_);
    commands->addRow(overwrite_);

    QVBoxLayout* layout = new QVBoxLayout{this};
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(description_);
    layout->addLayout(commands);

    connect(reload_, &QPushButton::clicked, this, [this] {
        if (observer_)
            observer_(MetadataConflictAction::reload);
    });

    connect(keep_, &QPushButton::clicked, this, [this] {
        if (observer_)
            observer_(MetadataConflictAction::keep);
    });

    connect(merge_, &QPushButton::clicked, this, [this] {
        if (observer_)
            observer_(MetadataConflictAction::merge);
    });

    connect(review_, &QPushButton::clicked, this, [this] {
        reviewed_ = true;
        overwrite_->setEnabled(true);
        render_description();

        if (observer_)
            observer_(MetadataConflictAction::review);
    });

    connect(overwrite_, &QPushButton::clicked, this, [this] {
        if (observer_)
            observer_(MetadataConflictAction::overwrite);
    });

    Text::on_change(*this, [this] { render_description(); });
    hide_conflict();
}

void MetadataConflictPanel::show_conflict(const QString& description)
{
    show_conflict([description] { return description; });
}

void MetadataConflictPanel::show_conflict(std::function<QString()> description)
{
    description_renderer_ = std::move(description);
    reviewed_ = false;
    overwrite_->setEnabled(false);
    render_description();
    setVisible(true);
}

void MetadataConflictPanel::render_description()
{
    auto description = description_renderer_ ? description_renderer_() : QString{};

    if (reviewed_)
        description += "\n" + Text::tr("Current values reviewed. Overwrite is enabled.");

    description_->setText(description);
}

void MetadataConflictPanel::hide_conflict()
{
    setVisible(false);
}

void MetadataConflictPanel::on_action(Observer observer)
{
    observer_ = std::move(observer);
}

} // namespace wiola::gui
