/**
 * @file
 * @brief Validated playlist reordering requests and complete entry permutations.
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

#include <wiola/library/records.hpp>

#include <optional>
#include <span>
#include <vector>

namespace wiola::app {

/// A move within the displayed projection. Hidden entries remain in the playlist.
/// Selected occurrences follow displayed order; an absent anchor means the end.
struct PlaylistReorder {
    std::vector<library::PlaylistEntryId> displayed;
    std::vector<library::PlaylistEntryId> moved;
    std::optional<library::PlaylistEntryId> before;
};

/// Validate identities and produce a complete permutation without mutating the source.
[[nodiscard]] std::optional<std::vector<library::PlaylistEntryRecord>> reordered_playlist_entries(
    std::span<const library::PlaylistEntryRecord> source, const PlaylistReorder& request
);

} // namespace wiola::app
