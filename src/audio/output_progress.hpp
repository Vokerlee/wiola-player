/**
 * @file
 * @brief Callback material, presentation position and downstream completion.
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

#include <wiola/media/stream_spec.hpp>

#include <algorithm>
#include <optional>

namespace wiola::audio {

enum class TimingAccuracy {
    estimated,
    measured,
};

struct PresentationPosition {
    pcm::Frames frames;
    TimingAccuracy accuracy{TimingAccuracy::estimated};
};

/// Completion of material already rendered, independently of the upstream PCM queue.
enum class DrainStatus {
    pending,
    estimated,
    confirmed,
};

struct OutputProgress {
    /// Monotonic material frames accepted by callbacks; excludes underrun padding.
    pcm::Frames rendered{};
    /// Same coordinate system, excluding material still queued for presentation. A backend
    /// without a presentation clock leaves this absent instead of claiming hardware accuracy.
    /// Reset may retire discarded coordinates; the global coordinate never rewinds.
    std::optional<PresentationPosition> presented;
    DrainStatus drain{DrainStatus::pending};

    [[nodiscard]] pcm::Frames position() const noexcept
    {
        return presented ? std::min(presented->frames, rendered) : rendered;
    }

    [[nodiscard]] bool drained() const noexcept { return drain != DrainStatus::pending; }

    /// Synchronous/test output with no presentation buffering.
    [[nodiscard]] static OutputProgress immediate(pcm::Frames frames) noexcept
    {
        return {
            .rendered = frames,
            .presented = PresentationPosition{frames, TimingAccuracy::measured},
            .drain = DrainStatus::confirmed
        };
    }
};

} // namespace wiola::audio
