/**
 * @file
 * @brief Playback position and submitted audio relative to one output baseline.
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

#include <cstddef>
#include <optional>

namespace wiola::engine {

/**
 * The frames submitted from one source position, measured against a monotonic output counter.
 *
 * Beginning and submitting belong to the decoding thread. Position may be read from another
 * thread through Playhead's publication protocol. Incomplete trailing samples are retained until
 * a later submission completes their frame.
 */
class PlaybackEpoch {
public:
    explicit PlaybackEpoch(std::size_t num_channels) noexcept;

    /// Establishes a source/output origin. Before this, position is zero and drain is pending.
    void begin(pcm::Frames source_start, pcm::Frames output_baseline) noexcept;

    /// Counts newly submitted samples, retaining an incomplete frame for the next submission.
    void submit(std::size_t num_samples) noexcept;

    /// Complete frames submitted in this epoch.
    [[nodiscard]] pcm::Frames submitted() const noexcept;

    /// Samples submitted in this epoch, including an incomplete trailing frame.
    [[nodiscard]] std::size_t num_pushed() const noexcept;

    /// Whether callbacks consumed every complete frame queued in this epoch. This does not
    /// acknowledge downstream device drain; the transport checks OutputProgress separately.
    [[nodiscard]] bool drained(pcm::Frames output_frames) const noexcept;

    /// The source position corresponding to a presentation count, or a rendered fallback.
    [[nodiscard]] pcm::Frames position(pcm::Frames output_frames) const noexcept;

private:
    struct Origin {
        pcm::Frames source;
        pcm::Frames rendered;

        [[nodiscard]] pcm::Frames consumed(pcm::Frames output_frames) const noexcept
        {
            return output_frames > rendered ? output_frames - rendered : pcm::Frames{};
        }
    };

    std::size_t num_channels_;
    std::optional<Origin> origin_;
    pcm::Frames submitted_{};
    std::size_t partial_samples_{0};
};

} // namespace wiola::engine
