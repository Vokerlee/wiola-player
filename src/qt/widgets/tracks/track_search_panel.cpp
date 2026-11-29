/**
 * @file
 * @brief Multi-field track search with explicit reset controls.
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

#include "track_search_panel.hpp"

#include <qt/localization/translated_widgets.hpp>

#include <QFormLayout>
#include <QHBoxLayout>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace wiola::gui {

TrackSearchPanel::TrackSearchPanel(QWidget* parent)
    : QWidget{parent}
{
    setObjectName("trackSearchPanel");

    title_ = new QLineEdit{this};
    title_->setObjectName("searchTitle");
    Text::bind(*title_, &QWidget::setAccessibleName, [] { return Text::tr("Search title"); });

    artist_ = new QLineEdit{this};
    artist_->setObjectName("searchArtist");
    Text::bind(*artist_, &QWidget::setAccessibleName, [] { return Text::tr("Search artist"); });
    Text::bind(*artist_, &QLineEdit::setPlaceholderText, [] { return Text::tr("Artist"); });

    album_ = new QLineEdit{this};
    album_->setObjectName("searchAlbum");
    Text::bind(*album_, &QWidget::setAccessibleName, [] { return Text::tr("Search album"); });
    Text::bind(*album_, &QLineEdit::setPlaceholderText, [] { return Text::tr("Album"); });

    clear_title_ = Text::make<QPushButton>(this, [] { return Text::tr("Clear"); });
    clear_title_->setObjectName("clearSearchTitle");
    Text::bind(*clear_title_, &QWidget::setAccessibleName,
        [] { return Text::tr("Clear title search"); });

    clear_artist_ = Text::make<QPushButton>(this, [] { return Text::tr("Clear"); });
    clear_artist_->setObjectName("clearSearchArtist");
    Text::bind(*clear_artist_, &QWidget::setAccessibleName,
        [] { return Text::tr("Clear artist search"); });

    clear_album_ = Text::make<QPushButton>(this, [] { return Text::tr("Clear"); });
    clear_album_->setObjectName("clearSearchAlbum");
    Text::bind(*clear_album_, &QWidget::setAccessibleName,
        [] { return Text::tr("Clear album search"); });

    tags_ = new QLineEdit{this};
    tags_->setObjectName("searchTags");
    Text::bind(*tags_, &QWidget::setAccessibleName,
        [] { return Text::tr("Search custom tag keys and values"); });
    Text::bind(*tags_, &QLineEdit::setPlaceholderText, [] { return Text::tr("Tag key or value"); });

    clear_tags_ = Text::make<QPushButton>(this, [] { return Text::tr("Clear"); });
    clear_tags_->setObjectName("clearSearchTags");
    Text::bind(*clear_tags_, &QWidget::setAccessibleName,
        [] { return Text::tr("Clear tag search"); });

    reset_ = Text::make<QPushButton>(this, [] { return Text::tr("Reset search"); });
    reset_->setObjectName("resetTrackSearch");
    Text::bind(*reset_, &QWidget::setAccessibleName,
        [] { return Text::tr("Reset all search fields"); });

    results_ = new QLabel{this};
    results_->setObjectName("trackSearchResults");
    Text::bind(*results_, &QWidget::setAccessibleName,
        [] { return Text::tr("Search result count"); });

    Text::bind(*title_, &QLineEdit::setPlaceholderText,
        [] { return Text::tr("Search track titles…"); });
    title_->setClearButtonEnabled(true);
    clear_title_->hide();

    more_ = new QToolButton{this};
    more_->setObjectName("advancedTrackSearch");
    Text::bind(*more_, &QToolButton::setText, [] { return Text::tr("More filters"); });
    more_->setCheckable(true);
    more_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    more_->setArrowType(Qt::RightArrow);

    advanced_ = new QWidget{this};

    auto* fields = new QFormLayout{advanced_};
    fields->setContentsMargins(0, 0, 0, 0);

    const auto add_field = [fields](const char* source, QLineEdit* input, QPushButton* clear) {
        input->setClearButtonEnabled(true);
        clear->hide();
        add_translated_row(*fields, *input, [source] { return Text::tr(source); });
    };
    add_field(QT_TRANSLATE_NOOP("wiola::gui::Text", "Artist"), artist_, clear_artist_);
    add_field(QT_TRANSLATE_NOOP("wiola::gui::Text", "Album"), album_, clear_album_);
    add_field(QT_TRANSLATE_NOOP("wiola::gui::Text", "Tags"), tags_, clear_tags_);
    advanced_->hide();
    connect(more_, &QToolButton::toggled, this, [this](bool expanded) {
        advanced_->setVisible(expanded);
        more_->setArrowType(expanded ? Qt::DownArrow : Qt::RightArrow);
    });

    auto* search = new QHBoxLayout;
    search->addWidget(title_, 1);
    search->addWidget(more_);
    search->addWidget(reset_);

    auto* layout = new QVBoxLayout{this};
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addLayout(search);
    layout->addWidget(advanced_);
    layout->addWidget(results_);

    const auto changed = [this] {
        if (observer_)
            observer_(query());
    };

    connect(title_, &QLineEdit::textChanged, this, changed);
    connect(artist_, &QLineEdit::textChanged, this, changed);
    connect(album_, &QLineEdit::textChanged, this, changed);
    connect(tags_, &QLineEdit::textChanged, this, changed);
    connect(clear_tags_, &QPushButton::clicked, tags_, &QLineEdit::clear);
    connect(clear_title_, &QPushButton::clicked, title_, &QLineEdit::clear);
    connect(clear_artist_, &QPushButton::clicked, artist_, &QLineEdit::clear);
    connect(clear_album_, &QPushButton::clicked, album_, &QLineEdit::clear);
    connect(reset_, &QPushButton::clicked, this, &TrackSearchPanel::reset);

    Text::on_change(*this, [this] { show_results(visible_, total_, pending_); });
}

void TrackSearchPanel::set_custom_tags_visible(bool visible)
{
    custom_tags_visible_ = visible;
    auto* fields = static_cast<QFormLayout*>(advanced_->layout());
    fields->setRowVisible(tags_, visible);
    show_query(query());
}

library::SearchQuery TrackSearchPanel::query() const
{
    return {.title = title_->text().toStdString(),
        .artist = artist_->text().toStdString(),
        .album = album_->text().toStdString(),
        .tags = tags_->text().toStdString(),
        .filters = {}};
}

void TrackSearchPanel::show_query(const library::SearchQuery& query)
{
    const QSignalBlocker title{title_}, artist{artist_}, album{album_}, tags{tags_};
    title_->setText(QString::fromStdString(query.title));
    artist_->setText(QString::fromStdString(query.artist));
    album_->setText(QString::fromStdString(query.album));
    tags_->setText(QString::fromStdString(query.tags));
    more_->setChecked(!query.artist.empty() || !query.album.empty() ||
        (custom_tags_visible_ && !query.tags.empty()));
}

void TrackSearchPanel::show_results(std::size_t visible, std::size_t total, bool pending)
{
    visible_ = visible;
    total_ = total;
    pending_ = pending;
    results_->setText(pending
            ? QString{Text::tr("Updating results…")}
            : Text::tr("%1 of %n tracks", nullptr, static_cast<int>(total)).arg(visible));
    results_->setAccessibleDescription(results_->text());
}

void TrackSearchPanel::on_changed(Observer observer)
{
    observer_ = std::move(observer);
}

void TrackSearchPanel::reset()
{
    show_query({});
    if (observer_)
        observer_(query());
}

} // namespace wiola::gui
