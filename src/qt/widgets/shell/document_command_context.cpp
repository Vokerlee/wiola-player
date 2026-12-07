/**
 * @file
 * @brief A length of time, written the way a listener reads it.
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

#include "document_command_context.hpp"

#include <variant>

namespace wiola::gui {

std::vector<engine::QueueEntryId> DocumentCommandContext::queue_occurrences() const
{
    std::vector<engine::QueueEntryId> result;
    if (document.is_queue())
        for (const auto& track : selection)
            if (const auto* id = std::get_if<engine::QueueEntryId>(&track.occurrence))
                result.push_back(*id);
    return result;
}

std::vector<library::PlaylistEntryId> DocumentCommandContext::playlist_entries() const
{
    std::vector<library::PlaylistEntryId> result;
    if (document.playlist())
        for (const auto& track : selection)
            if (const auto* id = std::get_if<library::PlaylistEntryId>(&track.occurrence))
                result.push_back(*id);
    return result;
}

std::vector<app::MediaTransfer> DocumentCommandContext::transfers() const
{
    std::vector<app::MediaTransfer> result;
    result.reserve(selection.size());
    for (const auto& track : selection)
        result.push_back({track.media, track.location});
    return result;
}

std::vector<std::filesystem::path> DocumentCommandContext::selected_paths() const
{
    std::vector<std::filesystem::path> result;
    for (const auto& track : selection)
        if (!track.location.empty())
            result.push_back(track.location);
    return result;
}

} // namespace wiola::gui
