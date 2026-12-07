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

#include "player_control.hpp"

#include <wiola/app/playback/playback_service.hpp>
#include <wiola/app/playback/volume_control.hpp>

#include <algorithm>
#include <cmath>
#include <exception>

namespace wiola::app {

PlayerControl::PlayerControl(PlaybackService& playback, VolumeControl& volume,
    QueueControl::Persist persist)
    : playback_{playback}
    , volume_{volume}
    , queue_{playback, std::move(persist)}
{
}

void PlayerControl::check_owner() const noexcept
{
    static_cast<void>(lifetime_.observe().get());
}

ControlResult PlayerControl::set_equalizer_enabled(bool enabled)
{
    check_owner();
    if (!playback_.accepting())
        return ControlError::shutting_down;
    return presets_.set_enabled(enabled);
}

void PlayerControl::bind_equalizer(EqualizerControl::Handle equalizer)
{
    check_owner();
    presets_.bind(std::move(equalizer));
}

ControlQuery<PresetState> PlayerControl::preset_state(std::optional<PresetScope> scope) const
{
    check_owner();
    if (!playback_.accepting())
        return ControlError::shutting_down;
    return presets_.state(scope);
}

ControlQuery<PresetCatalog> PlayerControl::preset_catalog(std::optional<PresetScope> scope) const
{
    check_owner();
    if (!playback_.accepting())
        return ControlError::shutting_down;
    return presets_.catalog(scope);
}

ControlResult PlayerControl::apply_preset(const EqualizerPresetId& id,
    std::optional<PresetScope> scope)
{
    check_owner();
    if (!playback_.accepting())
        return ControlError::shutting_down;
    return presets_.apply(id, scope);
}

void PlayerControl::bind_catalog(CatalogControl::Handle catalog)
{
    check_owner();
    catalog_ = std::move(catalog);
}

ControlQuery<SearchPage> PlayerControl::search(library::SearchQuery query, std::size_t limit,
    std::optional<SearchCursor> cursor) const
{
    check_owner();
    if (!playback_.accepting())
        return ControlError::shutting_down;
    const auto* catalog = catalog_.get();
    if (!catalog)
        return ControlError::unavailable;
    return catalog->search(std::move(query), limit, std::move(cursor));
}

ControlQuery<PlaylistPage> PlayerControl::playlists(std::size_t limit,
    std::optional<PlaylistCursor> cursor) const
{
    check_owner();
    if (!playback_.accepting())
        return ControlError::shutting_down;
    const auto* catalog = catalog_.get();
    if (!catalog)
        return ControlError::unavailable;
    return catalog->playlists(limit, std::move(cursor));
}

ControlQuery<PlaylistEntriesPage> PlayerControl::entries(const library::PlaylistId& playlist,
    std::size_t limit, std::optional<PlaylistEntryCursor> cursor) const
{
    check_owner();
    if (!playback_.accepting())
        return ControlError::shutting_down;
    const auto* catalog = catalog_.get();
    if (!catalog)
        return ControlError::unavailable;
    return catalog->entries(playlist, limit, std::move(cursor));
}

ControlQuery<QueuePage> PlayerControl::queue(std::size_t limit,
    std::optional<QueueCursor> cursor) const
{
    check_owner();
    if (!playback_.accepting())
        return ControlError::shutting_down;
    return queue_.page(limit, std::move(cursor));
}

ControlResult PlayerControl::after_queue(Handle alive, ControlResult result)
{
    if (auto* owner = alive.get())
        owner->collect_completions();
    return result;
}

ControlResult PlayerControl::open_playlist(const library::PlaylistId& playlist,
    std::optional<library::PlaylistEntryId> selected)
{
    check_owner();
    if (!playback_.accepting())
        return ControlError::shutting_down;
    const auto* catalog = catalog_.get();
    if (!catalog)
        return ControlError::unavailable;
    collect_completions();
    auto alive = handle();
    return after_queue(std::move(alive), queue_.replace_saved(*catalog, playlist, selected));
}

ControlResult PlayerControl::play_queue(engine::QueueEntryId occurrence)
{
    check_owner();
    collect_completions();
    auto alive = handle();
    return after_queue(std::move(alive), queue_.play(occurrence));
}

ControlResult PlayerControl::clear_queue()
{
    check_owner();
    collect_completions();
    auto alive = handle();
    return after_queue(std::move(alive), queue_.clear());
}

ControlResult PlayerControl::remove_queue(std::span<const engine::QueueEntryId> occurrences)
{
    check_owner();
    collect_completions();
    auto alive = handle();
    return after_queue(std::move(alive), queue_.remove(occurrences));
}

ControlResult PlayerControl::append_resources(std::vector<media::ResourceReference> resources)
{
    check_owner();
    collect_completions();
    auto alive = handle();
    return after_queue(std::move(alive), queue_.append(std::move(resources)));
}

ControlResult PlayerControl::append_media(std::span<const library::MediaId> media)
{
    return insert_media(media, QueueInsertion::append);
}

ControlResult PlayerControl::open_resources(std::vector<media::ResourceReference> resources)
{
    check_owner();
    collect_completions();
    auto alive = handle();
    return after_queue(std::move(alive), queue_.replace(std::move(resources)));
}

ControlResult PlayerControl::open_media(std::span<const library::MediaId> media)
{
    return insert_media(media, QueueInsertion::replace);
}

ControlResult PlayerControl::insert_media(std::span<const library::MediaId> media,
    QueueInsertion insertion)
{
    check_owner();
    if (!playback_.accepting())
        return ControlError::shutting_down;
    const auto* catalog = catalog_.get();
    if (!catalog)
        return ControlError::unavailable;
    const auto alive = handle();
    auto resolved = catalog->resolve(media);
    if (const auto* error = std::get_if<ControlError>(&resolved))
        return *error;

    auto selected = std::get<ResolvedMedia>(std::move(resolved));
    auto* owner = alive.get();
    if (!owner)
        return ControlError::shutting_down;
    auto result = insertion == QueueInsertion::append
        ? owner->append_resources(std::move(selected.resources))
        : owner->open_resources(std::move(selected.resources));
    if (auto* effect = std::get_if<ControlEffect>(&result))
        effect->unavailable_count = selected.unavailable;
    return result;
}

ControlResult PlayerControl::append_playlist(const library::PlaylistId& playlist,
    const std::vector<MediaTransfer>& media)
{
    check_owner();
    if (!playback_.accepting())
        return ControlError::shutting_down;
    auto* catalog = catalog_.get();
    if (!catalog)
        return ControlError::unavailable;
    return catalog->append_playlist(playlist, media);
}

ControlResult PlayerControl::remove_playlist_entries(const library::PlaylistId& playlist,
    std::span<const library::PlaylistEntryId> entries)
{
    check_owner();
    if (!playback_.accepting())
        return ControlError::shutting_down;
    auto* catalog = catalog_.get();
    if (!catalog)
        return ControlError::unavailable;
    return catalog->remove_entries(playlist, entries);
}

PlayerControlState PlayerControl::state() const
{
    check_owner();
    const auto* current = playback_.playlist().current();
    const auto preset = presets_.state();
    const auto* equalizer = std::get_if<PresetState>(&preset);

    return {.playback = playback_.snapshot(),
        .occurrence = current ? std::optional{current->id()} : std::nullopt,
        .repeat = playback_.repeat(),
        .volume_position = volume_.position(),
        .volume_maximum = volume_.max_position(),
        .shuffled = playback_.shuffled(),
        .boosted = volume_.boosted(),
        .accepting = playback_.accepting(),
        .equalizer = equalizer ? std::optional{*equalizer} : std::nullopt};
}

void PlayerControl::collect_completions()
{
    check_owner();
    completions_.ingest(playback_.open_request(), playback_.pending_open(),
        playback_.take_outcomes());
}

void PlayerControl::synchronize()
{
    collect_completions();
    if (observers_.has_observers())
        observers_.publish({state(), completions_.sequence()});
}

ControlObservers::Subscription PlayerControl::observe(ControlObservers::Observer observer)
{
    check_owner();
    return observers_.observe(std::move(observer));
}

ControlCompletions PlayerControl::completions(std::uint64_t after) const
{
    check_owner();
    return completions_.since(after);
}

ControlResult PlayerControl::set_playback(PlaybackIntent intent)
{
    check_owner();
    if (!playback_.accepting())
        return ControlError::shutting_down;
    if (!playback_.loaded())
        return ControlError::unavailable;

    const auto before = playback_.state();
    engine::CommandResult result;
    switch (intent) {
    case PlaybackIntent::playing:
        if (playback_.playing())
            return ControlEffect{};
        result = before == engine::PlaybackState::paused ? playback_.resume() : playback_.play();
        break;
    case PlaybackIntent::paused:
        if (before == engine::PlaybackState::paused)
            return ControlEffect{};
        result = playback_.pause();
        break;
    case PlaybackIntent::stopped:
        if (before == engine::PlaybackState::stopped)
            return ControlEffect{};
        playback_.stop();
        return ControlEffect{playback_.state() != before};
    default:
        return ControlError::invalid_argument;
    }

    if (result != engine::CommandResult::accepted)
        return ControlError::unavailable;

    return ControlEffect{playback_.state() != before};
}

ControlResult PlayerControl::skip(TrackDirection direction)
{
    check_owner();
    if (!playback_.accepting())
        return ControlError::shutting_down;

    collect_completions();
    bool accepted;
    switch (direction) {
    case TrackDirection::next:
        accepted = playback_.next_track();
        break;
    case TrackDirection::previous:
        accepted = playback_.previous_track();
        break;
    default:
        return ControlError::invalid_argument;
    }

    if (!accepted)
        return ControlError::unavailable;

    collect_completions();
    return ControlEffect{true, ControlDurability::not_required, playback_.open_request()};
}

ControlResult PlayerControl::set_repeat(engine::RepeatMode repeat)
{
    check_owner();
    if (!playback_.accepting())
        return ControlError::shutting_down;

    switch (repeat) {
    case engine::RepeatMode::none:
    case engine::RepeatMode::all:
    case engine::RepeatMode::track:
        break;
    default:
        return ControlError::invalid_argument;
    }

    const bool changed = playback_.repeat() != repeat;
    playback_.set_repeat(repeat);
    return ControlEffect{changed};
}

ControlResult PlayerControl::set_shuffled(bool shuffled)
{
    check_owner();
    if (!playback_.accepting())
        return ControlError::shutting_down;
    if (playback_.shuffled() == shuffled)
        return ControlEffect{};

    playback_.shuffle(shuffled);
    return ControlEffect{playback_.shuffled() == shuffled};
}

ControlResult PlayerControl::set_volume(int position)
{
    check_owner();
    if (!playback_.accepting())
        return ControlError::shutting_down;

    const auto before = volume_.position();
    const bool changed = std::clamp(position, 0, volume_.max_position()) != before;
    const auto durability =
        volume_.writes_are_durable() ? ControlDurability::saved : ControlDurability::pending;
    try {
        volume_.set_position(position);
    } catch (const std::exception&) {
        return ControlEffect{changed, ControlDurability::failed};
    }

    // A semantic write may dispose this facade. All result facts were captured before it.
    return ControlEffect{changed, durability};
}

ControlResult PlayerControl::seek(const SeekRequest& request)
{
    check_owner();
    if (!playback_.accepting())
        return ControlError::shutting_down;
    if (!request.target.valid() || !std::isfinite(request.position.seconds()))
        return ControlError::invalid_argument;

    const auto current = playback_.snapshot();
    if (!current.identity || !current.seekable || !current.total_time ||
        *current.total_time <= units::Time{})
        return ControlError::unavailable;
    if (*current.identity != request.target)
        return ControlError::stale_target;

    auto position = request.position;
    switch (request.mode) {
    case SeekMode::absolute:
        if (position < units::Time{} || position > *current.total_time)
            return ControlError::invalid_argument;
        break;
    case SeekMode::relative:
        position = current.time_played + request.position;
        position = std::clamp(position, units::Time{}, *current.total_time);
        break;
    default:
        return ControlError::invalid_argument;
    }

    if (position == current.time_played)
        return ControlEffect{};

    playback_.seek(position);
    return ControlEffect{true};
}

} // namespace wiola::app
