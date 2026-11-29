/**
 * @file
 * @brief One second-order section.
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

#include "spectrum_analyzer.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace wiola::audio {

double SpectrumBin::dbfs(double floor) const noexcept
{
    if (!std::isfinite(power) || power <= 0.0)
        return floor;

    return std::max(floor, 10.0 * std::log10(power));
}

SpectrumAnalyzer::SpectrumAnalyzer(std::size_t frames)
{
    if (frames < 8 || frames > 65536 || !std::has_single_bit(frames))
        throw std::invalid_argument{"spectrum size must be a power of two from 8 through 65536"};

    window_.resize(frames);
    permutation_.resize(frames);
    roots_.resize(frames / 2);
    work_.resize(frames);
    const auto bits = static_cast<std::size_t>(std::bit_width(frames) - 1);

    for (std::size_t index = 0; index < frames; ++index) {
        window_[index] = 0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * index / frames);
        coherent_sum_ += window_[index];
        auto value = index;
        std::size_t reversed{0};

        for (std::size_t bit = 0; bit < bits; ++bit) {
            reversed = (reversed << 1) | (value & 1);
            value >>= 1;
        }

        permutation_[index] = reversed;
    }

    for (std::size_t index = 0; index < roots_.size(); ++index)
        roots_[index] = std::polar(1.0, -2.0 * std::numbers::pi * index / frames);
}

void SpectrumAnalyzer::transform() noexcept
{
    const auto size = work_.size();

    for (std::size_t length = 2; length <= size; length *= 2) {
        const auto half = length / 2;
        const auto stride = size / length;

        for (std::size_t start = 0; start < size; start += length) {
            for (std::size_t offset = 0; offset < half; ++offset) {
                const auto odd = work_[start + offset + half] * roots_[offset * stride];
                const auto even = work_[start + offset];
                work_[start + offset] = even + odd;
                work_[start + offset + half] = even - odd;
            }
        }
    }
}

Spectrum SpectrumAnalyzer::analyze(pcm::StreamSpec spec, std::span<const float> samples)
{
    const auto required = spec.checked_samples_per(pcm::Frames{frames()});

    if (!required || samples.size() != *required)
        throw std::invalid_argument{"spectrum input must contain exactly one complete PCM window"};

    Spectrum result;
    result.spec = spec;
    result.bins.resize(frames() / 2 + 1);

    for (std::size_t index = 0; index < result.bins.size(); ++index)
        result.bins[index].frequency = spec.sample_rate * (static_cast<double>(index) / frames());

    for (std::size_t channel = 0; channel < spec.num_channels; ++channel) {
        for (std::size_t frame = 0; frame < frames(); ++frame) {
            const auto sample = samples[frame * spec.num_channels + channel];
            const bool finite = std::isfinite(sample);
            result.invalid_samples += !finite;
            work_[permutation_[frame]] = (finite ? sample : 0.0) * window_[frame];
        }

        transform();

        for (std::size_t index = 0; index < result.bins.size(); ++index) {
            const double scale = (index == 0 || index == frames() / 2 ? 1.0 : 2.0) / coherent_sum_;
            result.bins[index].power += std::norm(work_[index]) * scale * scale / spec.num_channels;
        }
    }

    return result;
}

} // namespace wiola::audio
