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

#include "completion_history.hpp"
#include "control_types.hpp"

#include <wiola/foundation/owner_thread_lifetime.hpp>
#include <wiola/playback/queue_entry_id.hpp>
#include <wiola/playback/repeat_mode.hpp>
#include <wiola/playback/snapshot.hpp>

#include <optional>

namespace wiola::app {

class PlaybackService;
class VolumeControl;

struct PlayerControlState {
    engine::PlaybackSnapshot playback;
    std::optional<engine::QueueEntryId> occurrence;
    engine::RepeatMode repeat{engine::RepeatMode::none};
    int volume_position{0};
    int volume_maximum{0};
    bool shuffled{false};
    bool boosted{false};
    bool accepting{false};
};

/// The nonmoving application aggregate owns the collaborators and destroys this facade first.
/// Clients retain an owner-thread observation, never an asynchronously captured service borrow.
class PlayerControl final {
public:
    using Handle = core::OwnerThreadLifetime<PlayerControl>::Observation;

    PlayerControl(PlaybackService& playback, VolumeControl& volume);
    PlayerControl(const PlayerControl&) = delete;
    PlayerControl& operator=(const PlayerControl&) = delete;
    PlayerControl(PlayerControl&&) = delete;
    PlayerControl& operator=(PlayerControl&&) = delete;

    [[nodiscard]] PlayerControlState state() const;
    [[nodiscard]] ControlResult set_playback(PlaybackIntent intent);
    [[nodiscard]] ControlResult skip(TrackDirection direction);
    [[nodiscard]] ControlResult set_repeat(engine::RepeatMode repeat);
    [[nodiscard]] ControlResult set_shuffled(bool shuffled);
    [[nodiscard]] ControlResult set_volume(int position);
    [[nodiscard]] ControlResult seek(const SeekRequest& request);

    /// Host calls after the existing playback pump. Clients never drain engine outcomes.
    void synchronize();
    [[nodiscard]] ControlCompletions completions(std::uint64_t after = 0) const;

    [[nodiscard]] Handle handle() const noexcept { return lifetime_.observe(); }

private:
    void check_owner() const noexcept;

    PlaybackService& playback_;
    VolumeControl& volume_;
    CompletionHistory completions_;
    core::OwnerThreadLifetime<PlayerControl> lifetime_{*this};
};

} // namespace wiola::app
