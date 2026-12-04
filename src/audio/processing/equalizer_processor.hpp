/**
 * @file
 * @brief Realtime equalizer processing and filter history.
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

#include "biquad.hpp"
#include "equalizer_config.hpp"
#include "equalizer_publication.hpp"
#include "peak_guard.hpp"

#include <wiola/media/stream_spec.hpp>

#include <array>
#include <atomic>
#include <cstddef>
#include <span>
#include <vector>

namespace wiola::audio {

class EqualizerParameters;

/// Processing-thread owner of filter history. Processing allocates, locks, and destroys nothing.
class EqualizerProcessor {
public:
    explicit EqualizerProcessor(EqualizerParameters& parameters) noexcept;

    EqualizerProcessor(const EqualizerProcessor&) = delete;
    EqualizerProcessor& operator=(const EqualizerProcessor&) = delete;
    EqualizerProcessor(EqualizerProcessor&&) = delete;
    EqualizerProcessor& operator=(EqualizerProcessor&&) = delete;

    /// Preallocates history for `spec`. The output must be stopped while configuring.
    void configure(pcm::StreamSpec spec);

    void reset() noexcept;

    /// Applies one complete prepared bank at this block boundary.
    void process(std::span<float> samples) noexcept;

    [[nodiscard]] float reduction_db() const noexcept
    {
        return reduction_.load(std::memory_order_relaxed);
    }

private:
    PeakGuard protection_;
    static_assert(std::atomic<float>::is_always_lock_free);
    std::atomic<float> reduction_{0};
    EqualizerParameters& parameters_;

    struct State {
        std::vector<Biquad> filters;
        Biquad input_history;
        EqualizerPublication::Bank settings{};

        void accept(const EqualizerPublication::Bank& bank,
            const State* previous = nullptr) noexcept;
        void process(std::span<double> samples) noexcept;
    };

    static constexpr std::size_t chunk_frames{128};
    static constexpr double transition_seconds{0.01};
    std::array<State, 2> states_{};
    std::vector<double> scratch_;
    std::size_t channels_{0};
    std::size_t active_{0};
    std::size_t transition_frames_{1};
    std::size_t progress_{0};
    bool transitioning_{false};
};

} // namespace wiola::audio
