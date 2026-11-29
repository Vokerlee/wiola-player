/**
 * @file
 * @brief Typed track column identities and shared presentation descriptors.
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

#include "track_column.hpp"

#include <qt/localization/text.hpp>
#include <qt/widgets/appearance/presentation_tokens.hpp>
#include <wiola/library/tags.hpp>

namespace wiola::gui {

const std::array<TrackColumnDescriptor, num_columns>& standard_track_columns()
{
    static const PresentationTokens t;
    static const std::array<TrackColumnDescriptor, num_columns> columns{
        {{cover, "", t.playlist.artwork.cover_size + t.playlist.row_padding, QHeaderView::Fixed, {},
             Qt::DecorationRole},
         {title, QT_TRANSLATE_NOOP("wiola::gui::Text", "Title"), 200, QHeaderView::Stretch,
                TrackSortKey{.field = TrackSortField::title}},
         {artist, QT_TRANSLATE_NOOP("wiola::gui::Text", "Artist"),
                t.playlist.artist_column_width, QHeaderView::Interactive,
                TrackSortKey{.field = TrackSortField::artist}},
         {album, QT_TRANSLATE_NOOP("wiola::gui::Text", "Album"), t.playlist.album_column_width,
                QHeaderView::Interactive, TrackSortKey{.field = TrackSortField::album}},
         {length, QT_TRANSLATE_NOOP("wiola::gui::Text", "Length"),
                t.playlist.length_column_width, QHeaderView::Fixed,
                TrackSortKey{.field = TrackSortField::duration}}}
    };

    return columns;
}

TrackColumnDescriptor tag_track_column(std::string label)
{
    const auto key = library::normalized_tag_text(label);
    return {CustomTagColumn{key}, std::move(label), 120, QHeaderView::Interactive,
        TrackSortKey::for_tag(key)};
}

} // namespace wiola::gui
