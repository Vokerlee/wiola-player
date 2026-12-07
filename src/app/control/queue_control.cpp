/**
 * @file
 * @brief Application-owned control facade and owned listener state.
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

#include "queue_control.hpp"

#include <wiola/app/playback/playback_service.hpp>

#include <algorithm>
#include <atomic>

namespace wiola::app {
namespace {

std::atomic<std::uint64_t> next_queue{1};

}

QueueControl::QueueControl(PlaybackService& playback)
    : playback_{playback}
    , identity_{next_queue.fetch_add(1, std::memory_order_relaxed)}
{
}

ControlQuery<QueuePage> QueueControl::page(std::size_t limit,
    std::optional<QueueCursor> cursor) const
{
    if (!limit || limit > maximum_page_size)
        return ControlError::invalid_argument;

    const auto& queue = playback_.playlist();
    const auto snapshot = playback_.snapshot();
    const QueueVersion version{identity_, queue.structural_revision(), queue.metadata_revision()};
    if (cursor && cursor->version != version)
        return ControlError::stale_target;

    std::size_t offset{};
    if (cursor) {
        const auto index = queue.index_of(cursor->after);
        if (!index)
            return ControlError::stale_target;
        offset = *index + 1;
    }

    const auto entries = queue.tracks();
    QueuePage result{.version = version,
        .total = entries.size(),
        .selected = queue.current() ? std::optional{queue.current()->id()} : std::nullopt,
        .installed = snapshot.identity,
        .playing = snapshot.playing};
    const auto end = offset + std::min(limit, entries.size() - offset);
    result.tracks.reserve(end - offset);
    for (auto index = offset; index < end; ++index) {
        const auto& entry = entries[index];
        const auto& metadata = entry.metadata();
        result.tracks.push_back({entry.id(), entry.resource(), metadata.title, metadata.artist,
            metadata.album});
    }
    if (end < entries.size())
        result.next = QueueCursor{version, result.tracks.back().id};
    return result;
}

} // namespace wiola::app
