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

#include "catalog_control.hpp"
#include "queue_control.hpp"

#include <wiola/app/playback/playback_queue.hpp>
#include <wiola/app/playback/playback_service.hpp>

#include <algorithm>
#include <atomic>
#include <exception>
#include <utility>

namespace wiola::app {
namespace {

std::atomic<std::uint64_t> next_queue{1};

}

QueueControl::QueueControl(PlaybackService& playback, Persist persist)
    : playback_{playback}
    , persist_{std::move(persist)}
    , identity_{next_queue.fetch_add(1, std::memory_order_relaxed)}
{
}

ControlEffect QueueControl::keep(ControlEffect effect)
{
    const auto persist = persist_;
    if (!persist)
        return effect;

    try {
        effect.durability = persist();
    } catch (const std::exception&) {
        effect.durability = ControlDurability::failed;
    }
    return effect;
}

ControlResult QueueControl::replace_saved(const CatalogControl& catalog,
    const library::PlaylistId& playlist, std::optional<library::PlaylistEntryId> selected)
{
    if (!playback_.accepting())
        return ControlError::shutting_down;
    auto opened = catalog.open_playlist(playback_, playlist, selected);
    if (const auto* error = std::get_if<ControlError>(&opened))
        return *error;
    const auto& result = std::get<PlaybackQueueResult>(opened);
    if (!result.requested)
        return ControlError::unavailable;
    return keep({true, ControlDurability::not_required, result.receipt, result.queued,
        result.unavailable});
}

ControlResult QueueControl::play(engine::QueueEntryId occurrence)
{
    if (!playback_.accepting())
        return ControlError::shutting_down;
    if (!occurrence.valid())
        return ControlError::invalid_argument;
    const auto index = playback_.playlist().index_of(occurrence);
    if (!index)
        return ControlError::not_found;
    // The occurrence resolves on this same serialized owner; no callback can change the index.
    static_cast<void>(playback_.play_track(*index));
    return keep({true, ControlDurability::not_required, playback_.open_request(), 1});
}

ControlResult QueueControl::clear()
{
    if (!playback_.accepting())
        return ControlError::shutting_down;
    const auto before = playback_.snapshot();
    const auto removed = playback_.playlist().tracks().size();
    playback_.clear();
    return keep({removed != 0 || before.state != playback_.state(), ControlDurability::not_required,
        {}, removed});
}

ControlResult QueueControl::remove(std::span<const engine::QueueEntryId> occurrences)
{
    if (!playback_.accepting())
        return ControlError::shutting_down;
    if (occurrences.empty())
        return ControlError::invalid_argument;

    std::vector<engine::QueueEntryId> unique{occurrences.begin(), occurrences.end()};
    std::ranges::sort(unique);
    if (std::ranges::adjacent_find(unique) != unique.end() ||
        std::ranges::any_of(unique, [](auto id) { return !id.valid(); }))
        return ControlError::invalid_argument;
    for (const auto id : occurrences)
        if (!playback_.playlist().index_of(id))
            return ControlError::not_found;

    for (const auto id : occurrences)
        static_cast<void>(playback_.remove(*playback_.playlist().index_of(id)));
    return keep({true, ControlDurability::not_required, {}, occurrences.size()});
}

ControlResult QueueControl::append(std::vector<media::ResourceReference> resources)
{
    if (!playback_.accepting())
        return ControlError::shutting_down;
    if (resources.empty() || std::ranges::any_of(resources, &media::ResourceReference::empty))
        return ControlError::invalid_argument;

    const auto result = PlaybackQueue{}.append_resources(playback_, std::move(resources));
    playback_.set_repeat(engine::RepeatMode::none);
    const auto receipt = result.receipt.id ? std::optional{result.receipt} : std::nullopt;
    return keep({true, ControlDurability::not_required, receipt, result.queued,
        result.unavailable});
}

ControlResult QueueControl::replace(std::vector<media::ResourceReference> resources)
{
    if (!playback_.accepting())
        return ControlError::shutting_down;
    if (resources.empty() || std::ranges::any_of(resources, &media::ResourceReference::empty))
        return ControlError::invalid_argument;

    const auto result = PlaybackQueue{}.replace_with_resources(playback_, std::move(resources));
    return keep({true, ControlDurability::not_required, result.receipt, result.queued,
        result.unavailable});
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
