/**
 * @file
 * @brief Dirty-aware standard metadata editor with validation and cancellation.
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

#include "standard_metadata_editor.hpp"

#include <qt/localization/translated_widgets.hpp>

#include <QFormLayout>
#include <QVBoxLayout>

#include <algorithm>
#include <charconv>
#include <type_traits>
#include <utility>

namespace wiola::gui {

namespace {

QString qt(const std::string& text)
{
    return QString::fromStdString(text);
}

QString number(std::optional<std::uint32_t> value)
{
    return value ? QString::number(*value) : QString{};
}

std::optional<std::uint32_t> number(const QString& text)
{
    const std::string value = text.toStdString();
    std::uint32_t parsed{0};
    const auto result = std::from_chars(value.data(), value.data() + value.size(), parsed);

    if (value.empty() || result.ec != std::errc{} || result.ptr != value.data() + value.size())
        return std::nullopt;

    return parsed;
}

bool valid_number(const QString& text)
{
    return text.isEmpty() || number(text).has_value();
}

QLineEdit* field(QWidget* parent, const char* name, const char* source)
{
    QLineEdit* input = new QLineEdit{parent};
    input->setObjectName(name);
    Text::bind(*input, &QWidget::setAccessibleName, [source] { return Text::tr(source); });
    // A UTF-16 input capacity is only an upper bound; catalog admission checks encoded bytes.
    input->setMaxLength(static_cast<int>(library::max_metadata_text_bytes));

    return input;
}

} // namespace

StandardMetadataEditor::StandardMetadataEditor(QWidget* parent)
    : QWidget{parent}
{
    setObjectName("standardMetadataEditor");

    status_ = new QLabel{this};
    status_->setObjectName("standardMetadataStatus");
    status_->setWordWrap(true);
    Text::bind(*status_, &QWidget::setAccessibleName,
        [] { return Text::tr("Metadata edit status"); });

    title_ = field(this, "standardTitle", QT_TRANSLATE_NOOP("wiola::gui::Text", "Title"));
    artist_ = field(this, "standardArtist", QT_TRANSLATE_NOOP("wiola::gui::Text", "Artist"));
    album_ = field(this, "standardAlbum", QT_TRANSLATE_NOOP("wiola::gui::Text", "Album"));
    genre_ = field(this, "standardGenre", QT_TRANSLATE_NOOP("wiola::gui::Text", "Genre"));
    year_ = field(this, "standardYear", QT_TRANSLATE_NOOP("wiola::gui::Text", "Year"));
    comment_ = field(this, "standardComment", QT_TRANSLATE_NOOP("wiola::gui::Text", "Comment"));
    composer_ = field(this, "standardComposer", QT_TRANSLATE_NOOP("wiola::gui::Text", "Composer"));
    track_number_ =
        field(this, "standardTrackNumber", QT_TRANSLATE_NOOP("wiola::gui::Text", "Track number"));
    disc_number_ =
        field(this, "standardDiscNumber", QT_TRANSLATE_NOOP("wiola::gui::Text", "Disc number"));

    apply_ = Text::make<QPushButton>(this, [] { return Text::tr("Apply"); });
    apply_->setObjectName("applyStandardMetadata");
    Text::bind(*apply_, &QWidget::setAccessibleName,
        [] { return Text::tr("Apply standard metadata changes"); });

    cancel_ = Text::make<QPushButton>(this, [] { return Text::tr("Cancel"); });
    cancel_->setObjectName("cancelStandardMetadata");
    Text::bind(*cancel_, &QWidget::setAccessibleName,
        [] { return Text::tr("Cancel standard metadata changes"); });

    QFormLayout* fields = new QFormLayout;
    fields->setRowWrapPolicy(QFormLayout::WrapLongRows);
    fields->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    add_translated_row(*fields, *title_, [] { return Text::tr("Title"); });
    add_translated_row(*fields, *artist_, [] { return Text::tr("Artist"); });
    add_translated_row(*fields, *album_, [] { return Text::tr("Album"); });
    add_translated_row(*fields, *genre_, [] { return Text::tr("Genre"); });
    add_translated_row(*fields, *year_, [] { return Text::tr("Year"); });
    add_translated_row(*fields, *comment_, [] { return Text::tr("Comment"); });
    add_translated_row(*fields, *composer_, [] { return Text::tr("Composer"); });
    add_translated_row(*fields, *track_number_, [] { return Text::tr("Track"); });
    add_translated_row(*fields, *disc_number_, [] { return Text::tr("Disc"); });

    auto* commands = new QFormLayout;
    commands->setRowWrapPolicy(QFormLayout::WrapLongRows);
    commands->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    commands->addRow(apply_, cancel_);

    save_file_ = Text::make<QPushButton>(this, [] { return Text::tr("Apply and save to file"); });
    save_file_->setObjectName("saveMetadataToFile");
    Text::bind(*save_file_, &QWidget::setAccessibleName,
        [] { return Text::tr("Apply changes and save embedded metadata to file"); });
    Text::bind(*save_file_, &QWidget::setToolTip, [] {
        return Text::tr("Writes changed fields when the format supports them. Application "
                        "overrides remain if file writing fails.");
    });
    commands->addRow(save_file_);

    file_status_ = new QLabel{this};
    file_status_->setObjectName("metadataFileStatus");
    file_status_->setWordWrap(true);
    Text::bind(*file_status_, &QWidget::setAccessibleName,
        [] { return Text::tr("Embedded file write status"); });
    connect(save_file_, &QPushButton::clicked, this, [this] {
        if (file_observer_ && dirty() && valid_numbers()) {
            session_.set_draft(patch());
            file_observer_(session_);
        }
    });

    QVBoxLayout* layout = new QVBoxLayout{this};
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addLayout(fields);
    layout->addLayout(commands);
    layout->addWidget(status_);
    layout->addWidget(file_status_);

    for (QLineEdit* input : {title_, artist_, album_, genre_, year_, comment_, composer_,
             track_number_, disc_number_}) {
        connect(input, &QLineEdit::textChanged, this, [this, input] {
            if (populating_)
                return;

            touched_.insert(input);
            feedback_ = {};

            if (valid_numbers())
                session_.set_draft(patch());

            update_actions();
        });
    }

    connect(apply_, &QPushButton::clicked, this, [this] {
        if (observer_ && dirty() && valid_numbers()) {
            session_.set_draft(patch());
            observer_(session_);
        }
    });

    connect(cancel_, &QPushButton::clicked, this, [this] { discard(); });

    show_track(nullptr);
    Text::on_change(*this, [this] {
        for (auto* field : mixed_)
            field->setPlaceholderText(Text::tr("Mixed values"));

        update_actions();
        file_status_->setText(file_feedback_
                ? file_feedback_()
                : Text::tr("File writing is explicit. Format support is checked before writing."));
    });
}

void StandardMetadataEditor::show_track(const library::TrackRecord* track)
{
    show_tracks(track != nullptr ? std::vector<const library::TrackRecord*>{track}
                                 : std::vector<const library::TrackRecord*>{});
}

void StandardMetadataEditor::show_tracks(const std::vector<const library::TrackRecord*>& tracks)
{
    show_session(app::MetadataEditSession::capture(tracks));
}

void StandardMetadataEditor::show_session(app::MetadataEditSession next)
{
    offered_ = std::move(next);

    if (retains_draft()) {
        if (!session_.same_targets(offered_))
            show_status(Text::tr(
                "Draft retained for the original selection. Apply to that selection, or Cancel to "
                "inspect the current selection. External changes are checked on Apply."
            ));
        return;
    }

    if (initialized_ && session_.same_targets(offered_))
        return;

    discard();
}

void StandardMetadataEditor::discard()
{
    session_ = offered_;
    initialized_ = true;
    mixed_.clear();

    const auto mix = [&](QLineEdit* field, app::StandardMetadataField id) {
        if (session_.mixed(id))
            mixed_.insert(field);
    };
    mix(title_, app::StandardMetadataField::title);
    mix(artist_, app::StandardMetadataField::artist);
    mix(album_, app::StandardMetadataField::album);
    mix(genre_, app::StandardMetadataField::genre);
    mix(year_, app::StandardMetadataField::year);
    mix(comment_, app::StandardMetadataField::comment);
    mix(composer_, app::StandardMetadataField::composer);
    mix(track_number_, app::StandardMetadataField::track_number);
    mix(disc_number_, app::StandardMetadataField::disc_number);
    feedback_ = {};
    populate();
}

library::ResolvedMetadata StandardMetadataEditor::current() const
{
    library::ResolvedMetadata current = session_.common();
    current.title = title_->text().toStdString();
    current.artist = artist_->text().toStdString();
    current.album = album_->text().toStdString();
    current.genre = genre_->text().toStdString();
    current.year = number(year_->text());
    current.comment = comment_->text().toStdString();
    current.composer = composer_->text().toStdString();
    current.track_number = number(track_number_->text());
    current.disc_number = number(disc_number_->text());

    return current;
}

library::StandardMetadataPatch StandardMetadataEditor::patch() const
{
    const library::ResolvedMetadata values = current();
    library::StandardMetadataPatch result;
    const auto assign = [this](QLineEdit* field, auto& target, const auto& value) {
        if (!touched_.contains(field))
            return;

        using Edit = std::decay_t<decltype(target)>;

        if constexpr (std::is_same_v<typename Edit::Value, std::string>)
            target = value;
        else
            target = value ? Edit{*value} : Edit::clear();
    };

    assign(title_, result.title, values.title);
    assign(artist_, result.artist, values.artist);
    assign(album_, result.album, values.album);
    assign(genre_, result.genre, values.genre);
    assign(year_, result.year, values.year);
    assign(comment_, result.comment, values.comment);
    assign(composer_, result.composer, values.composer);
    assign(track_number_, result.track_number, values.track_number);
    assign(disc_number_, result.disc_number, values.disc_number);

    return result;
}

bool StandardMetadataEditor::valid_numbers() const
{
    return valid_number(year_->text()) && valid_number(track_number_->text()) &&
        valid_number(disc_number_->text());
}

bool StandardMetadataEditor::dirty() const
{
    return session_.valid() && !touched_.empty() &&
        (current() != session_.common() ||
            std::ranges::any_of(touched_, [this](auto* field) { return mixed_.contains(field); }));
}

void StandardMetadataEditor::populate()
{
    populating_ = true;
    touched_.clear();

    for (QLineEdit* input :
        {title_, artist_, album_, genre_, year_, comment_, composer_, track_number_, disc_number_})
        input->setPlaceholderText(mixed_.contains(input) ? Text::tr("Mixed values") : QString{});

    title_->setText(qt(session_.common().title));
    artist_->setText(qt(session_.common().artist));
    album_->setText(qt(session_.common().album));
    genre_->setText(qt(session_.common().genre));
    year_->setText(number(session_.common().year));
    comment_->setText(qt(session_.common().comment));
    composer_->setText(qt(session_.common().composer));
    track_number_->setText(number(session_.common().track_number));
    disc_number_->setText(number(session_.common().disc_number));
    populating_ = false;
    update_actions();
}

void StandardMetadataEditor::update_actions()
{
    for (QLineEdit* input :
        {title_, artist_, album_, genre_, year_, comment_, composer_, track_number_, disc_number_})
        input->setEnabled(session_.valid());

    const bool changed = dirty();
    apply_->setEnabled(changed && valid_numbers());
    save_file_->setEnabled(changed && valid_numbers());
    cancel_->setEnabled(!touched_.empty());

    if (!session_.valid())
        status_->setText(Text::tr("Select a track to edit standard metadata."));
    else if (feedback_)
        status_->setText(feedback_());
    else if (!valid_numbers())
        status_->setText(Text::tr("Year and track/disc numbers must be non-negative integers."));
    else if (changed)
        status_->setText(Text::tr("Unsaved application changes. Embedded file data is unchanged."));
    else if (session_.overrides_present())
        status_->setText(
            Text::tr("Application overrides are active. Embedded file data is unchanged.")
        );
    else
        status_->setText(Text::tr("Embedded values. Edits are stored in the application."));

    status_->setAccessibleDescription(status_->text());

    for (auto* input : {year_, track_number_, disc_number_})
        input->setAccessibleDescription(valid_numbers() ? QString{} : status_->text());
}

void StandardMetadataEditor::show_status(const QString& status)
{
    show_status(status.isEmpty() ? StatusRenderer{} : StatusRenderer{[status] { return status; }});
}

void StandardMetadataEditor::show_status(StatusRenderer status)
{
    feedback_ = std::move(status);
    update_actions();
}

void StandardMetadataEditor::show_file_status(const QString& status)
{
    show_file_status([status] { return status; });
}

void StandardMetadataEditor::show_file_status(StatusRenderer status)
{
    file_feedback_ = std::move(status);
    file_status_->setText(file_feedback_ ? file_feedback_() : QString{});
}

void StandardMetadataEditor::on_apply(Observer observer)
{
    observer_ = std::move(observer);
}

} // namespace wiola::gui
