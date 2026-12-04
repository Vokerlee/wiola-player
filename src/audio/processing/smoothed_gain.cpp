/**
 * @file
 * @brief Bounded smooth attenuation for measured comparisons.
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

#include "smoothed_gain.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>

namespace wiola::audio {

struct SmoothedGain::Impl {
    struct Prepared final : Stage::Preparation {
        Prepared(Impl& target, pcm::StreamSpec format)
            : owner{target}
            , spec{format}
        {
        }

        void activate() noexcept override
        {
            owner.channels = spec.num_channels;
            owner.step = 1 / std::max(1.0, spec.sample_rate.hz() * 0.02);
            owner.target.store(1, std::memory_order_relaxed);
            owner.current = 1;
        }

        Impl& owner;
        pcm::StreamSpec spec;
    };

    static_assert(std::atomic<float>::is_always_lock_free);
    std::atomic<float> target{1};
    double current{1};
    double step{1};
    std::size_t channels{0};
};

SmoothedGain::SmoothedGain()
    : impl_{std::make_unique<Impl>()}
{
}

SmoothedGain::~SmoothedGain() = default;

bool SmoothedGain::set_gain(float gain) noexcept
{
    if (!std::isfinite(gain) || gain < 0 || gain > 1)
        return false;
    impl_->target.store(gain, std::memory_order_relaxed);
    return true;
}

float SmoothedGain::gain() const noexcept
{
    return impl_->target.load(std::memory_order_relaxed);
}

void SmoothedGain::reset() noexcept
{
    impl_->current = gain();
}

std::unique_ptr<Stage::Preparation> SmoothedGain::prepare_change(pcm::StreamSpec spec)
{
    return std::make_unique<Impl::Prepared>(*impl_, spec);
}

void SmoothedGain::process(std::span<float> samples) noexcept
{
    if (!impl_->channels)
        return;
    const double target = gain();
    for (std::size_t frame = 0; frame + impl_->channels <= samples.size();
        frame += impl_->channels) {
        impl_->current += std::clamp(target - impl_->current, -impl_->step, impl_->step);
        for (std::size_t channel = 0; channel < impl_->channels; ++channel)
            samples[frame + channel] *= static_cast<float>(impl_->current);
    }
}

} // namespace wiola::audio
