/**
 * @file
 * @brief Typed listener commands and truthful application control outcomes.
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

#include <wiola/app/playback/equalizer_presets.hpp>
#include <wiola/playback/repeat_mode.hpp>
#include <wiola/playback/snapshot.hpp>

#include <cstdint>
#include <memory>
#include <optional>
#include <variant>
#include <vector>

namespace wiola::library {

class CommitReceipt;

}

namespace wiola::app {

struct PresetState {
    audio::EqualizerMode mode{audio::EqualizerMode::other};
    bool enabled{false};
    std::optional<EqualizerPresetId> matched{};
    std::uint64_t library_revision{};
    bool identities_persisted{true};
    bool operator==(const PresetState&) const = default;
};

struct WholeOutput {
    bool operator==(const WholeOutput&) const = default;
};

struct EqualizerRoute {
    std::optional<std::size_t> channel{};
    bool operator==(const EqualizerRoute&) const = default;
};

/// Mode and comparison are captured when the intent is formed, before any nested GUI event loop.
struct PresetScope {
    audio::EqualizerMode mode{audio::EqualizerMode::other};
    std::size_t comparison{};
    std::variant<WholeOutput, EqualizerRoute> target{WholeOutput{}};
    bool operator==(const PresetScope&) const = default;
};

struct PlayerControlState {
    engine::PlaybackSnapshot playback;
    std::optional<engine::QueueEntryId> occurrence;
    engine::RepeatMode repeat{engine::RepeatMode::none};
    int volume_position{0};
    int volume_maximum{0};
    bool shuffled{false};
    bool boosted{false};
    bool accepting{false};
    std::optional<PresetState> equalizer{};
};

struct ControlObservation {
    PlayerControlState player;
    std::uint64_t completion_cursor{};
};

/// A desired state, independent of a play/pause button's current presentation.
enum class PlaybackIntent {
    playing,
    paused,
    stopped,
};

/// Navigation is a non-idempotent step through the existing playback order.
enum class TrackDirection {
    next,
    previous,
};

enum class SeekMode {
    absolute,
    relative,
};

/// The target is copied from a loaded-media snapshot, not inferred from a queue row.
struct SeekRequest {
    engine::PlaybackIdentity target;
    units::Time position;
    SeekMode mode{SeekMode::absolute};
};

/// Rejection before a requested operation can be applied.
enum class ControlError {
    unavailable,
    shutting_down,
    invalid_argument,
    stale_target,
    not_found,
    incompatible_mode,
};

/// Persistence is independent of whether the audible/application effect took place.
enum class ControlDurability {
    not_required,
    pending,
    saved,
    failed,
};

struct ControlEffect {
    bool changed{false};
    ControlDurability durability{ControlDurability::not_required};

    std::optional<engine::OperationReceipt> operation{};
    std::size_t accepted_count{};
    std::size_t unavailable_count{};
    std::uint64_t persistence_revision{};
    std::shared_ptr<const library::CommitReceipt> persistence{};

    bool operator==(const ControlEffect&) const = default;
};

enum class ControlCompletionStatus {
    completed,
    failed,
    retired,
};

struct ControlCompletion {
    std::uint64_t sequence{};
    engine::OperationReceipt request;
    ControlCompletionStatus status{ControlCompletionStatus::completed};
    std::optional<engine::OperationError> error;
};

struct ControlCompletions {
    std::vector<ControlCompletion> values;
    std::uint64_t next{};
    bool resynchronize{false};
};

/// A completed synchronous command. Asynchronous loading has its own receipt/outcome contract.
using ControlResult = std::variant<ControlEffect, ControlError>;

template<typename Value>
using ControlQuery = std::variant<Value, ControlError>;

} // namespace wiola::app
