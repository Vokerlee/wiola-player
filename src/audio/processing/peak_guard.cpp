/**
 * @file
 * @brief Frame-linked sample peak protection.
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

#include "peak_guard.hpp"

#include <algorithm>
#include <cmath>

namespace wiola::audio {

void PeakGuard::configure(pcm::StreamSpec spec) noexcept
{
    channels_ = spec.valid() ? spec.num_channels : 0;
    release_ = channels_ ? std::exp(-1.0 / (0.1 * spec.sample_rate.hz())) : 0;
    reset();
}

void PeakGuard::reset() noexcept
{
    gain_ = 1;
}

float PeakGuard::reduction_db() const noexcept
{
    return static_cast<float>(-20 * std::log10(gain_));
}

void PeakGuard::process(std::span<double> samples) noexcept
{
    if (!channels_)
        return;
    for (std::size_t frame = 0; frame + channels_ <= samples.size(); frame += channels_) {
        double peak{0};
        for (std::size_t channel = 0; channel < channels_; ++channel) {
            auto& sample = samples[frame + channel];
            if (!std::isfinite(sample))
                sample = 0;
            peak = std::max(peak, std::abs(sample));
        }
        constexpr double ceiling{0.999};
        const double allowed = peak > ceiling ? ceiling / peak : 1;
        gain_ = std::min(allowed, 1 - release_ * (1 - gain_));
        for (std::size_t channel = 0; channel < channels_; ++channel)
            samples[frame + channel] *= gain_;
    }
}

} // namespace wiola::audio
