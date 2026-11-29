/**
 * @file
 * @brief Playback activity matched independently of browser selection.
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

#include "track_row.hpp"

#include <variant>

namespace wiola::gui {

/// Queue rows identify a single occurrence; library views identify the playing recording.
/// Absence of this value means playback has stopped or no media is loaded.
struct TrackPlayback {
    enum class Activity {
        playing,
        paused,
    };

    std::variant<engine::QueueEntryId, library::MediaId> target;
    Activity activity{Activity::playing};

    [[nodiscard]] bool matches(const TrackRow& row) const noexcept
    {
        if (const auto* queue = std::get_if<engine::QueueEntryId>(&target)) {
            const auto* occurrence = std::get_if<engine::QueueEntryId>(&row.id);

            return queue->valid() && occurrence && *occurrence == *queue;
        }

        const auto& media = std::get<library::MediaId>(target);

        return media.valid() && row.media == media;
    }

    bool operator==(const TrackPlayback&) const = default;
};

} // namespace wiola::gui
