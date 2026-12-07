/**
 * @file
 * @brief Coherent application-facing playback state independent of GUI event types.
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

#include <wiola/media/resource.hpp>
#include <wiola/playback/open_result.hpp>
#include <wiola/playback/operation_outcome.hpp>
#include <wiola/playback/queue_entry_id.hpp>
#include <wiola/playback/state.hpp>
#include <wiola/units.hpp>

#include <cstddef>
#include <optional>

namespace wiola::engine {

/// One installed load, even if the same queue occurrence is played again.
struct PlaybackIdentity {
    QueueEntryId occurrence;
    OperationId generation{0};

    [[nodiscard]] constexpr bool valid() const noexcept
    {
        return occurrence.valid() && generation != 0;
    }

    bool operator==(const PlaybackIdentity&) const = default;
};

struct PlaybackSnapshot {
    PlaybackState state{PlaybackState::idle};
    OpenResult open_result{OpenResult::opened};
    media::ResourceReference track;
    std::optional<std::size_t> queue_position;
    std::size_t structural_revision{0};
    std::size_t metadata_revision{0};
    std::size_t selection_revision{0};
    units::Time time_played{};
    std::optional<units::Time> total_time;
    bool loaded{false};
    bool playing{false};
    bool seekable{false};
    /// Loaded media can differ from the selected queue occurrence during a replacement.
    std::optional<PlaybackIdentity> identity;
    /// Logical load admission, independent of whether cancelled driver I/O is still busy.
    std::optional<OperationId> pending_open;
};

} // namespace wiola::engine
