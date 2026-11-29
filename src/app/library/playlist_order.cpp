/**
 * @file
 * @brief Identity-based playlist moves that retain hidden occurrences.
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

#include "playlist_order.hpp"

#include <algorithm>
#include <map>
#include <set>

namespace wiola::app {

std::optional<std::vector<library::PlaylistEntryRecord>> reordered_playlist_entries(
    std::span<const library::PlaylistEntryRecord> source, const PlaylistReorder& request
)
{
    if (request.displayed.empty() || request.moved.empty())
        return {};

    std::map<library::PlaylistEntryId, const library::PlaylistEntryRecord*> entries;

    for (const auto& entry : source)
        if (!entries.emplace(entry.id, &entry).second)
            return {};

    std::set<library::PlaylistEntryId> displayed, moved;

    for (const auto& id : request.displayed)
        if (!entries.contains(id) || !displayed.insert(id).second)
            return {};

    for (const auto& id : request.moved)
        if (!displayed.contains(id) || !moved.insert(id).second)
            return {};

    if (request.before && (!displayed.contains(*request.before) || moved.contains(*request.before)))
        return {};

    std::vector<library::PlaylistEntryRecord> ordered{source.begin(), source.end()};
    auto projected = request.displayed.begin();

    for (auto& entry : ordered)
        if (displayed.contains(entry.id))
            entry = *entries.at(*projected++);

    std::erase_if(ordered, [&](const auto& entry) { return moved.contains(entry.id); });

    std::vector<library::PlaylistEntryRecord> block;

    for (const auto& id : request.displayed)
        if (moved.contains(id))
            block.push_back(*entries.at(id));

    const auto anchor = request.before
        ? std::ranges::find(ordered, *request.before, &library::PlaylistEntryRecord::id)
        : ordered.end();
    ordered.insert(anchor, block.begin(), block.end());

    return ordered;
}

} // namespace wiola::app
