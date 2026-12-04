/**
 * @file
 * @brief Lift and cut, one band at a time.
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

#include "latest_buffer.hpp"
#include "level_meter.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace wiola::audio {

struct LevelMeter::Impl {
    struct Prepared final : Stage::Preparation {
        Prepared(Impl& target, pcm::StreamSpec value)
            : owner{target}
            , spec{value}
        {
        }

        void activate() noexcept override
        {
            owner.current.spec = spec;
            owner.decay = std::pow(10.0, -12.0 / (20 * spec.sample_rate.hz()));
            owner.clear();
        }

        Impl& owner;
        pcm::StreamSpec spec;
    };

    void clear() noexcept
    {
        const auto spec = current.spec;
        const auto epoch = current.epoch + 1;
        current = {.spec = spec, .epoch = epoch};
        hold_frames = 0;
        readings.publish(current);
    }

    LatestBuffer<LevelSnapshot> readings;
    LevelSnapshot current;
    double hold_frames{0};
    double decay{1};
};

double LevelSnapshot::dbfs(double amplitude) noexcept
{
    return amplitude > 0 && std::isfinite(amplitude) ? 20 * std::log10(amplitude)
                                                     : -std::numeric_limits<double>::infinity();
}

LevelMeter::LevelMeter()
    : impl_{std::make_unique<Impl>()}
{
}

LevelMeter::~LevelMeter() = default;

LevelSnapshot LevelMeter::snapshot() noexcept
{
    return impl_->readings.acquire();
}

std::unique_ptr<Stage::Preparation> LevelMeter::prepare_change(pcm::StreamSpec spec)
{
    return std::make_unique<Impl::Prepared>(*impl_, spec);
}

void LevelMeter::reset() noexcept
{
    impl_->clear();
}

void LevelMeter::process(std::span<float> samples) noexcept
{
    auto& value = impl_->current;
    if (!value.spec.valid() || value.epoch == 0)
        return;
    const auto frames = samples.size() / value.spec.num_channels;
    if (!frames)
        return;
    samples = samples.first(frames * value.spec.num_channels);
    double squared{0}, peak{0};
    for (std::size_t frame = 0; frame < frames; ++frame) {
        double frame_peak{0};
        for (std::size_t channel = 0; channel < value.spec.num_channels; ++channel) {
            const float sample = samples[frame * value.spec.num_channels + channel];
            if (!std::isfinite(sample)) {
                ++value.overloads;
                continue;
            }
            const double magnitude = std::abs(static_cast<double>(sample));
            squared += magnitude * magnitude;
            frame_peak = std::max(frame_peak, magnitude);
            if (magnitude > 1)
                ++value.overloads;
        }
        peak = std::max(peak, frame_peak);
        if (frame_peak >= value.held_peak) {
            value.held_peak = frame_peak;
            impl_->hold_frames = std::max(0.0, value.spec.sample_rate.hz() - 1);
        } else if (impl_->hold_frames > 0) {
            impl_->hold_frames -= 1;
        } else {
            value.held_peak = std::max(frame_peak, value.held_peak * impl_->decay);
        }
    }
    value.peak = peak;
    value.rms = std::sqrt(squared / samples.size());
    value.frames += frames;
    ++value.sequence;
    impl_->readings.publish(value);
}

} // namespace wiola::audio
