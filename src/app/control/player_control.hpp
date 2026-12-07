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

#pragma once

#include "catalog_control.hpp"
#include "completion_history.hpp"
#include "control_observers.hpp"
#include "control_types.hpp"
#include "preset_control.hpp"
#include "queue_control.hpp"

#include <wiola/foundation/owner_thread_lifetime.hpp>
#include <wiola/playback/queue_entry_id.hpp>
#include <wiola/playback/repeat_mode.hpp>
#include <wiola/playback/snapshot.hpp>

#include <optional>

namespace wiola::app {

class PlaybackService;
class VolumeControl;

/// The nonmoving application aggregate owns the collaborators and destroys this facade first.
/// Clients retain an owner-thread observation, never an asynchronously captured service borrow.
class PlayerControl final {
public:
    using Handle = core::OwnerThreadLifetime<PlayerControl>::Observation;

    PlayerControl(PlaybackService& playback, VolumeControl& volume,
        QueueControl::Persist persist = {});
    PlayerControl(const PlayerControl&) = delete;
    PlayerControl& operator=(const PlayerControl&) = delete;
    PlayerControl(PlayerControl&&) = delete;
    PlayerControl& operator=(PlayerControl&&) = delete;

    [[nodiscard]] ControlResult set_equalizer_enabled(bool enabled);

    void bind_equalizer(EqualizerControl::Handle equalizer);
    [[nodiscard]] ControlQuery<PresetState>
    preset_state(std::optional<PresetScope> scope = {}) const;
    [[nodiscard]] ControlQuery<PresetCatalog>
    preset_catalog(std::optional<PresetScope> scope = {}) const;
    [[nodiscard]] ControlResult apply_preset(const EqualizerPresetId& id,
        std::optional<PresetScope> scope = {});

    void bind_catalog(CatalogControl::Handle catalog);
    [[nodiscard]] ControlQuery<SearchPage> search(library::SearchQuery query,
        std::size_t limit = CatalogControl::maximum_page_size,
        std::optional<SearchCursor> cursor = {}) const;

    [[nodiscard]] ControlQuery<PlaylistPage>
    playlists(std::size_t limit = CatalogControl::maximum_page_size,
        std::optional<PlaylistCursor> cursor = {}) const;
    [[nodiscard]] ControlQuery<PlaylistEntriesPage> entries(const library::PlaylistId& playlist,
        std::size_t limit = CatalogControl::maximum_page_size,
        std::optional<PlaylistEntryCursor> cursor = {}) const;

    [[nodiscard]] ControlQuery<QueuePage> queue(std::size_t limit = QueueControl::maximum_page_size,
        std::optional<QueueCursor> cursor = {}) const;

    [[nodiscard]] ControlResult open_playlist(const library::PlaylistId& playlist,
        std::optional<library::PlaylistEntryId> selected = {});
    [[nodiscard]] ControlResult play_queue(engine::QueueEntryId occurrence);
    [[nodiscard]] ControlResult clear_queue();
    [[nodiscard]] ControlResult remove_queue(std::span<const engine::QueueEntryId> occurrences);
    [[nodiscard]] ControlResult append_resources(std::vector<media::ResourceReference> resources);
    [[nodiscard]] ControlResult append_media(std::span<const library::MediaId> media);
    [[nodiscard]] ControlResult open_resources(std::vector<media::ResourceReference> resources);
    [[nodiscard]] ControlResult open_media(std::span<const library::MediaId> media);

    [[nodiscard]] ControlResult append_playlist(const library::PlaylistId& playlist,
        const std::vector<MediaTransfer>& media);
    [[nodiscard]] ControlResult remove_playlist_entries(const library::PlaylistId& playlist,
        std::span<const library::PlaylistEntryId> entries);

    [[nodiscard]] PlayerControlState state() const;
    [[nodiscard]] ControlResult set_playback(PlaybackIntent intent);
    [[nodiscard]] ControlResult skip(TrackDirection direction);
    [[nodiscard]] ControlResult set_repeat(engine::RepeatMode repeat);
    [[nodiscard]] ControlResult set_shuffled(bool shuffled);
    [[nodiscard]] ControlResult set_volume(int position);
    [[nodiscard]] ControlResult seek(const SeekRequest& request);

    /// Host calls after the existing playback pump. Clients never drain engine outcomes.
    void synchronize();
    [[nodiscard]] ControlObservers::Subscription observe(ControlObservers::Observer observer);
    [[nodiscard]] ControlCompletions completions(std::uint64_t after = 0) const;

    [[nodiscard]] Handle handle() const noexcept { return lifetime_.observe(); }

private:
    void check_owner() const noexcept;
    void collect_completions();
    enum class QueueInsertion {
        replace,
        append,
    };
    ControlResult insert_media(std::span<const library::MediaId> media, QueueInsertion insertion);
    static ControlResult after_queue(Handle alive, ControlResult result);

    CatalogControl::Handle catalog_;
    PlaybackService& playback_;
    VolumeControl& volume_;
    QueueControl queue_;
    PresetControl presets_;
    CompletionHistory completions_;
    ControlObservers observers_;
    core::OwnerThreadLifetime<PlayerControl> lifetime_{*this};
};

} // namespace wiola::app
