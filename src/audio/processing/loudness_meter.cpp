/**
 * @file
 * @brief K-weighted short-term loudness measurement.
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

#include "biquad.hpp"
#include "loudness_meter.hpp"

#include <wiola/media/channel_layout.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <stdexcept>
#include <vector>

namespace wiola::audio {

struct LoudnessMeter::Impl {
    explicit Impl(pcm::StreamSpec spec)
        : channels{spec.num_channels}
        , block_frames{static_cast<std::size_t>(std::llround(spec.sample_rate.hz() / 10))}
        , scratch(256 * channels)
        , weights(channels)
    {
        if (!spec.valid() || spec.sample_rate.hz() < 8000 || spec.sample_rate.hz() > 768000 ||
            channels > 8)
            throw std::invalid_argument{"unsupported loudness stream"};

        known = true;
        for (std::size_t channel = 0; channel < channels; ++channel) {
            using R = pcm::ChannelRole;
            const auto role = pcm::channel_role(spec, channel);
            known = known && role != R::unknown;
            weights[channel] = role == R::low_frequency
                ? 0
                : (role == R::side_left || role == R::side_right || role == R::back_left ||
                              role == R::back_right
                          ? 1.41
                          : 1);
        }

        // ITU BS.1770 K weighting, bilinear transform at the actual stream rate.
        const double k = std::tan(std::numbers::pi * 1681.974450955533 / spec.sample_rate.hz());
        const double vh = std::pow(10., 3.999843853973347 / 20);
        const double vb = std::pow(vh, .4996667741545416);
        const double q = .7071752369554196;
        const double a = 1 + k / q + k * k;
        shelf.configure({(vh + vb * k / q + k * k) / a, 2 * (k * k - vh) / a,
                            (vh - vb * k / q + k * k) / a, 2 * (k * k - 1) / a,
                            (1 - k / q + k * k) / a},
            channels);

        const double h = std::tan(std::numbers::pi * 38.13547087602444 / spec.sample_rate.hz());
        const double den = 1 + h / .5003270373238773 + h * h;
        highpass.configure(
            {1, -2, 1, 2 * (h * h - 1) / den, (1 - h / .5003270373238773 + h * h) / den}, channels
        );
    }

    std::size_t channels, block_frames;
    std::vector<double> scratch, weights;
    Biquad shelf, highpass;
    std::array<double, 30> blocks{};
    std::size_t position{0}, count{0}, frames{0};
    double energy{0};
    bool known{false};
};

bool LoudnessMeter::supports(pcm::StreamSpec spec) noexcept
{
    if (!spec.valid() || spec.sample_rate.hz() < 8000 || spec.sample_rate.hz() > 768000 ||
        spec.num_channels > 8)
        return false;
    for (std::size_t channel = 0; channel < spec.num_channels; ++channel)
        if (pcm::channel_role(spec, channel) == pcm::ChannelRole::unknown)
            return false;
    return true;
}

LoudnessMeter::LoudnessMeter(pcm::StreamSpec spec)
    : impl_{std::make_unique<Impl>(spec)}
{
}

LoudnessMeter::~LoudnessMeter() = default;

void LoudnessMeter::reset() noexcept
{
    auto& p = *impl_;
    p.shelf.reset();
    p.highpass.reset();
    p.blocks.fill(0);
    p.position = p.count = p.frames = 0;
    p.energy = 0;
}

void LoudnessMeter::process(std::span<const float> samples) noexcept
{
    auto& p = *impl_;
    samples = samples.first(samples.size() - samples.size() % p.channels);
    while (!samples.empty()) {
        const auto size = std::min(p.scratch.size(), samples.size());
        auto work = std::span{p.scratch}.first(size);
        std::ranges::transform(samples.first(size), work.begin(),
            [](float x) { return std::isfinite(x) ? double(x) : 0.; });
        p.shelf.process(work);
        p.highpass.process(work);
        for (std::size_t offset = 0; offset < size; offset += p.channels) {
            for (std::size_t channel = 0; channel < p.channels; ++channel) {
                const auto x = work[offset + channel];
                p.energy += x * x * p.weights[channel];
            }
            if (++p.frames == p.block_frames) {
                p.blocks[p.position] = p.energy / static_cast<double>(p.frames);
                p.position = (p.position + 1) % p.blocks.size();
                p.count = std::min(p.count + 1, p.blocks.size());
                p.frames = 0;
                p.energy = 0;
            }
        }
        samples = samples.subspan(size);
    }
}

std::optional<double> LoudnessMeter::short_term() const noexcept
{
    const auto& p = *impl_;
    if (!p.known || p.count != p.blocks.size())
        return std::nullopt;
    double energy{0};
    for (double block : p.blocks)
        energy += block;
    const double lufs = -.691 + 10 * std::log10(energy / p.blocks.size());
    return std::isfinite(lufs) && lufs >= -70 ? std::optional{lufs} : std::nullopt;
}

} // namespace wiola::audio
