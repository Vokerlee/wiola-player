/**
 * @file
 * @brief Read-only presentation of track metadata, artwork, and availability.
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

#include "track_inspector.hpp"

#include <qt/localization/translated_widgets.hpp>
#include <qt/widgets/appearance/presentation_tokens.hpp>
#include <qt/widgets/controls/clock.hpp>
#include <wiola/library/records.hpp>
#include <wiola/qt/paths.hpp>

#include <QEvent>
#include <QFormLayout>
#include <QScrollArea>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace wiola::gui {

namespace {

QLabel* value(QWidget* parent, const QString& name)
{
    QLabel* label = new QLabel{parent};
    label->setObjectName(name);
    label->setTextFormat(Qt::PlainText);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    label->setWordWrap(true);
    label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);

    return label;
}

QString fallback(const std::string& text, const QString& empty)
{
    return text.empty() ? empty : QString::fromStdString(text);
}

} // namespace

TrackInspector::TrackInspector(QWidget* parent)
    : QWidget{parent}
{
    setObjectName("trackInspector");
    Text::bind(*this, &QWidget::setAccessibleName, [] { return Text::tr("Track inspector"); });
    setMinimumWidth(fontMetrics().averageCharWidth() * 16);

    context_label_ = value(this, "inspectorContext");

    artwork_label_ = new QLabel{this};
    artwork_label_->setObjectName("inspectorArtwork");
    artwork_label_->setAlignment(Qt::AlignCenter);

    title_ = value(this, "inspectorTitle");
    artist_ = value(this, "inspectorArtist");
    album_ = value(this, "inspectorAlbum");
    location_ = value(this, "inspectorLocation");
    duration_ = value(this, "inspectorDuration");
    availability_ = value(this, "inspectorAvailability");

    QFont heading = title_->font();
    heading.setBold(true);
    title_->setFont(heading);

    QFormLayout* fields = new QFormLayout;
    fields->setRowWrapPolicy(QFormLayout::WrapLongRows);
    fields->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    add_translated_row(*fields, *title_, [] { return Text::tr("Title"); });
    add_translated_row(*fields, *artist_, [] { return Text::tr("Artist"); });
    add_translated_row(*fields, *album_, [] { return Text::tr("Album"); });
    add_translated_row(*fields, *location_, [] { return Text::tr("Location"); });
    add_translated_row(*fields, *duration_, [] { return Text::tr("Duration"); });
    add_translated_row(*fields, *availability_, [] { return Text::tr("File"); });

    custom_tags_ = new CustomTagEditor{this};

    standard_metadata_ = new StandardMetadataEditor{this};

    conflicts_ = new MetadataConflictPanel{this};

    auto* root = new QVBoxLayout{this};
    const auto spacing = PresentationTokens{}.player.section_spacing;
    root->setContentsMargins(0, 0, spacing, spacing);

    auto* scroll = new QScrollArea{this};
    scroll->setObjectName("inspectorScroll");
    Text::bind(*scroll, &QWidget::setAccessibleName,
        [] { return Text::tr("Scrollable track inspector"); });
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);

    auto* content = new QWidget;
    auto* layout = new QVBoxLayout{content};
    layout->setContentsMargins(spacing, spacing, spacing, spacing);
    scroll->setWidget(content);
    root->addWidget(scroll);
    layout->addWidget(context_label_);
    layout->addWidget(artwork_label_);
    layout->addLayout(fields);

    const auto disclosure = [this, layout](const char* name, const QString& text,
                                QWidget* content) {
        auto* toggle = new QToolButton{this};
        toggle->setObjectName(name);
        toggle->setText(text);
        toggle->setAccessibleName(text);
        toggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        toggle->setCheckable(true);
        toggle->setArrowType(Qt::RightArrow);
        toggle->setFocusPolicy(Qt::StrongFocus);
        layout->addWidget(toggle);
        layout->addWidget(content);
        content->hide();
        connect(toggle, &QToolButton::toggled, content, [toggle, content](bool expanded) {
            content->setVisible(expanded);
            toggle->setArrowType(expanded ? Qt::DownArrow : Qt::RightArrow);
        });

        return toggle;
    };
    metadata_toggle_ =
        disclosure("metadataDisclosure", Text::tr("Edit track details"), standard_metadata_);
    layout->addWidget(conflicts_);
    tags_toggle_ = disclosure("customTagsDisclosure", Text::tr("Track tags"), custom_tags_);
    layout->addStretch();

    connect(standard_metadata_->findChild<QPushButton*>("cancelStandardMetadata"),
        &QPushButton::clicked, this, [this] {
            if (pending_context_) {
                auto next = std::move(*pending_context_);

                pending_context_.reset();
                show_context(std::move(next));
            }
        });

    Text::bind(*metadata_toggle_, &QToolButton::setText,
        [] { return Text::tr("Edit track details"); });
    Text::bind(*tags_toggle_, &QToolButton::setText, [] { return Text::tr("Track tags"); });
    Text::on_change(*this, [this] { render_context(); });
    show_context({});
}

void TrackInspector::set_custom_tags_visible(bool visible)
{
    tags_toggle_->setVisible(visible);
    custom_tags_->setVisible(visible && tags_toggle_->isChecked());
}

void TrackInspector::edit_details()
{
    metadata_toggle_->setChecked(true);
    standard_metadata_->setFocus(Qt::OtherFocusReason);
}

void TrackInspector::show_context(InspectorContext next)
{
    std::vector<const library::TrackRecord*> records;

    for (const auto& record : next.editable)
        records.push_back(&record);

    standard_metadata_->show_tracks(records);

    if (standard_metadata_->retains_draft()) {
        metadata_toggle_->setChecked(true);
        pending_context_ = std::move(next);
        context_label_->setText(Text::tr(
            "Editing original selection — draft retained. Cancel to inspect the current selection."
        ));

        return;
    }

    context_ = std::move(next);
    pending_context_.reset();

    const bool single = context_.tracks.size() == 1;
    const auto* editable =
        single && context_.editable.size() == 1 ? &context_.editable.front() : nullptr;
    custom_tags_->show_track(editable);
    render_context();
}

void TrackInspector::render_context()
{
    const bool single = context_.tracks.size() == 1;
    const auto* editable =
        single && context_.editable.size() == 1 ? &context_.editable.front() : nullptr;
    context_label_->setText(pending_context_
            ? Text::tr("Editing original selection — draft retained. Cancel to inspect the current "
                       "selection.")
            : context_.origin == InspectorContext::Origin::playing
            ? Text::tr("Now Playing — no explicit selection")
            : context_.origin == InspectorContext::Origin::selection
            ? Text::tr("Selection — %n track(s)", nullptr, static_cast<int>(context_.tracks.size()))
            : Text::tr("No selection"));

    if (!single) {
        artwork_label_->setPixmap(artwork_->cover(*this, {}, media::ArtworkReference{},
            {.cover_size = 96}));
        title_->setText(context_.tracks.empty()
                ? Text::tr("No track selected")
                : Text::tr("%n selected tracks — mixed values", nullptr,
                      static_cast<int>(context_.tracks.size())));
        artist_->clear();
        album_->clear();
        location_->clear();
        duration_->clear();
        availability_->clear();
        availability_->setProperty("missing", false);

        return;
    }

    const auto& track = context_.tracks.front();
    show_artwork();
    title_->setText(fallback(track.metadata.title, Text::tr("Unknown title")));
    artist_->setText(fallback(track.metadata.artist, Text::tr("Unknown artist")));
    album_->setText(fallback(track.metadata.album, Text::tr("Unknown album")));
    location_->setText(platform::qt::QtPathAdapter::display(track.location));
    duration_->setText(track.metadata.duration ? as_clock(*track.metadata.duration)
                                               : QString{Text::tr("Unknown")});

    const bool known = editable != nullptr;
    availability_->setText(known ? (track.missing ? Text::tr("Missing") : Text::tr("Available"))
                                 : Text::tr("Not checked"));
    availability_->setProperty("missing", known && track.missing);
}

void TrackInspector::show_artwork()
{
    if (!artwork_label_)
        return;
    if (context_.tracks.size() != 1)
        artwork_label_->setPixmap(artwork_->cover(*this, {}, media::ArtworkReference{},
            {.cover_size = 96}));
    else {
        const auto& row = context_.tracks.front();
        artwork_label_->setPixmap(artwork_->cover(*this, row.media, row.artwork, {.cover_size = 96},
            [this, id = row.media] {
                if (artwork_request_)
                    artwork_request_(id);
            }));
    }
}

void TrackInspector::refresh_artwork(const library::MediaId& media, media::ArtworkReference artwork)
{
    for (auto& row : context_.tracks)
        if (row.media == media &&
            (artwork.availability() != media::ArtworkAvailability::failed || !row.artwork))
            row.artwork = artwork;
    show_artwork();
}

void TrackInspector::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange)
        show_artwork();
}

} // namespace wiola::gui
