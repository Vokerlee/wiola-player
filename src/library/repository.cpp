/**
 * @file
 * @brief Compatible bounded playlist reads for repository adapters.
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

#include "repository.hpp"

#include <algorithm>

namespace wiola::library {

std::vector<PlaylistSummary> LibraryRepository::playlist_summaries(std::optional<PlaylistId> after,
    std::size_t limit) const
{
    auto records = playlists();
    std::ranges::sort(records, {}, &PlaylistRecord::id);
    std::vector<PlaylistSummary> result;
    result.reserve(std::min(limit, records.size()));
    for (const auto& record : records) {
        if (after && record.id <= *after)
            continue;
        if (result.size() == limit)
            break;
        result.push_back({record.id, record.name, record.entries.size()});
    }
    return result;
}

} // namespace wiola::library
