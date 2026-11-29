/**
 * @file
 * @brief Allocation-free callback progress and estimated drain deadlines.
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

#include "output_progress.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <limits>

namespace wiola::audio {

/// Single callback producer; observers never block. Records material separately from silence.
/// Estimated drain deadlines are supplied by the driver. This does not manufacture a hardware
/// presentation clock. Stop callbacks before discarding or destroying this owner.
class RenderClock final {
public:
    using Clock = std::chrono::steady_clock;
    using TimePoint = Clock::time_point;
    using Duration = Clock::duration;

    void record(pcm::Frames material, TimePoint now, Duration buffering) noexcept
    {
        if (material == pcm::Frames{})
            return;

        const auto delay = std::max(buffering, Duration::zero());
        const auto deadline = now > TimePoint::max() - delay ? TimePoint::max() : now + delay;
        deadline_.store(deadline.time_since_epoch().count(), std::memory_order_relaxed);

        const auto prior = rendered_.load(std::memory_order_relaxed);
        const auto room = std::numeric_limits<std::size_t>::max() - prior;
        // Publish the deadline before its material count; a concurrent newer deadline can
        // conservatively delay completion, but a new count cannot observe an older deadline.
        rendered_.store(prior + std::min(room, material.count()), std::memory_order_release);
    }

    [[nodiscard]] OutputProgress progress(TimePoint now) const noexcept
    {
        const auto rendered = rendered_.load(std::memory_order_acquire);
        const auto deadline = deadline_.load(std::memory_order_relaxed);
        auto drain = DrainStatus::confirmed;
        if (rendered != 0) {
            drain = now.time_since_epoch().count() < deadline ? DrainStatus::pending
                                                              : DrainStatus::estimated;
        }

        return {pcm::Frames{rendered}, std::nullopt, drain};
    }

    /// Retire discarded device buffering without resetting the monotonic material coordinate.
    void discard() noexcept { deadline_.store(Duration::min().count(), std::memory_order_relaxed); }

private:
    static_assert(std::atomic<Duration::rep>::is_always_lock_free);
    static_assert(std::atomic<std::size_t>::is_always_lock_free);
    std::atomic<std::size_t> rendered_{0};
    std::atomic<Duration::rep> deadline_{Duration::min().count()};
};

} // namespace wiola::audio
