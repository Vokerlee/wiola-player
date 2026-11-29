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

#include "playback_epoch.hpp"

namespace wiola::engine {

PlaybackEpoch::PlaybackEpoch(std::size_t num_channels) noexcept
    : num_channels_{num_channels}
{
}

void PlaybackEpoch::begin(pcm::Frames source_start, pcm::Frames output_baseline) noexcept
{
    origin_ = Origin{source_start, output_baseline};
    submitted_ = pcm::Frames{};
    partial_samples_ = 0;
}

void PlaybackEpoch::submit(std::size_t num_samples) noexcept
{
    const std::size_t total{partial_samples_ + num_samples};
    submitted_ += pcm::Frames{total / num_channels_};
    partial_samples_ = total % num_channels_;
}

pcm::Frames PlaybackEpoch::submitted() const noexcept
{
    return submitted_;
}

std::size_t PlaybackEpoch::num_pushed() const noexcept
{
    return submitted_.count() * num_channels_ + partial_samples_;
}

bool PlaybackEpoch::drained(pcm::Frames output_frames) const noexcept
{
    return origin_ && origin_->consumed(output_frames) >= submitted_;
}

pcm::Frames PlaybackEpoch::position(pcm::Frames output_frames) const noexcept
{
    return origin_ ? origin_->source + origin_->consumed(output_frames) : pcm::Frames{};
}

} // namespace wiola::engine
