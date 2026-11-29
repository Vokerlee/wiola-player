/**
 * @file
 * @brief User-facing names for saved playlists and legacy defaults.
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

#pragma once

#include <qt/localization/text.hpp>
#include <wiola/library/records.hpp>

#include <QString>

namespace wiola::gui {

[[nodiscard]] inline const char* playlist_name_source(const library::PlaylistRecord& playlist)
{
    return playlist.id.value == "playlist-migrated-queue" && playlist.name == "Migrated queue"
        ? QT_TRANSLATE_NOOP("wiola::gui::Text", "My playlist")
        : nullptr;
}

[[nodiscard]] inline QString playlist_name(const library::PlaylistRecord& playlist)
{
    if (const auto* source = playlist_name_source(playlist))
        return Text::tr(source);

    return QString::fromStdString(playlist.name);
}

} // namespace wiola::gui
