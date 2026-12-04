/**
 * @file
 * @brief Prepared, frame-preserving listening-effect processing.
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

#include "crossover.hpp"
#include "envelope.hpp"
#include "gain_curves.hpp"
#include "sound_tools.hpp"

#include <processing/latest_buffer.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

namespace wiola::audio {
namespace {

struct ChannelFilters {
    ComplementaryCrossover sibilance;
    ComplementaryCrossover rumble;
    double high{0};
    double sample{0};
};

struct ProcessorState {
    explicit ProcessorState(pcm::StreamSpec format)
        : spec{format}
        , channels(format.num_channels)
    {
        smoothing = -std::expm1(-1 / (0.02 * spec.sample_rate.hz()));
        sibilance.configure(spec.sample_rate.hz(), 0.0005, 0.06);
        full_band.configure(spec.sample_rate.hz(), 0.01, 0.12);
        for (auto& channel : channels) {
            channel.sibilance.configure(spec.sample_rate.hz(),
                std::min(6000., spec.sample_rate.hz() * 0.4));
            channel.rumble.configure(spec.sample_rate.hz(),
                std::min(40., spec.sample_rate.hz() * 0.4));
        }
    }

    void clear() noexcept
    {
        for (auto& channel : channels) {
            channel.sibilance.reset();
            channel.rumble.reset();
        }
        sibilance.reset();
        full_band.reset();
        deess = compress = rumble = 0;
    }

    pcm::StreamSpec spec;
    std::vector<ChannelFilters> channels;
    PeakEnvelope sibilance, full_band;
    SoundToolsSettings accepted;
    bool initialized{false};
    double smoothing{1}, deess{0}, compress{0}, rumble{0};
};

} // namespace

struct SoundTools::Impl {
    struct Prepared final : Stage::Preparation {
        Prepared(Impl& target, pcm::StreamSpec spec)
            : owner{target}
            , state{std::make_unique<ProcessorState>(spec)}
        {
        }

        void activate() noexcept override
        {
            owner.state.swap(state);
            owner.readings.publish({});
        }

        Impl& owner;
        std::unique_ptr<ProcessorState> state;
    };

    SoundToolsSettings accepted;
    LatestBuffer<SoundToolsSettings> parameters;
    LatestBuffer<SoundToolsReadings> readings;
    std::unique_ptr<ProcessorState> state;
};

SoundTools::SoundTools()
    : impl_{std::make_unique<Impl>()}
{
}

SoundTools::~SoundTools() = default;

bool SoundTools::apply(const SoundToolsSettings& settings) noexcept
{
    if (!settings.valid())
        return false;

    impl_->accepted = settings;
    impl_->parameters.publish(settings);
    return true;
}

SoundToolsSettings SoundTools::settings() const noexcept
{
    return impl_->accepted;
}

SoundToolsReadings SoundTools::readings() noexcept
{
    return impl_->readings.acquire();
}

std::unique_ptr<Stage::Preparation> SoundTools::prepare_change(pcm::StreamSpec spec)
{
    if (!spec.valid())
        throw std::invalid_argument{"invalid listening filter stream"};

    return std::make_unique<Impl::Prepared>(*impl_, spec);
}

void SoundTools::reset() noexcept
{
    if (impl_->state)
        impl_->state->clear();
    impl_->readings.publish({});
}

void SoundTools::process(std::span<float> samples) noexcept
{
    if (!impl_->state)
        return;

    auto& state = *impl_->state;
    const auto settings = impl_->parameters.acquire();
    const double rate = state.spec.sample_rate.hz();
    SoundToolsReadings reading{.deesser_available = settings.deesser.frequency.hz() < rate * 0.45,
        .rumble_available = settings.rumble.frequency.hz() < rate * 0.45};
    const double deess = settings.enabled && settings.deesser.enabled && reading.deesser_available
        ? settings.deesser.amount
        : 0;
    const double compress =
        settings.enabled && settings.compression.enabled ? settings.compression.amount : 0;
    const double rumble =
        settings.enabled && settings.rumble.enabled && reading.rumble_available ? 1 : 0;

    if (!state.initialized || state.accepted != settings) {
        for (auto& channel : state.channels) {
            channel.sibilance.set_frequency(rate,
                std::min(settings.deesser.frequency.hz(), rate * 0.4));
            channel.rumble.set_frequency(rate,
                std::min(settings.rumble.frequency.hz(), rate * 0.4));
        }
        state.accepted = settings;
        state.initialized = true;
    }

    if (deess == 0 && compress == 0 && rumble == 0 && state.deess < 1e-8 && state.compress < 1e-8 &&
        state.rumble < 1e-8) {
        state.clear();
        impl_->readings.publish(reading);
        return;
    }

    const auto count = state.spec.num_channels;
    for (std::size_t offset = 0; offset + count <= samples.size(); offset += count) {
        state.deess += state.smoothing * (deess - state.deess);
        state.compress += state.smoothing * (compress - state.compress);
        state.rumble += state.smoothing * (rumble - state.rumble);
        double high_peak{0}, full_peak{0};

        for (std::size_t index = 0; index < count; ++index) {
            auto& channel = state.channels[index];
            double sample = samples[offset + index];
            if (!std::isfinite(sample)) {
                sample = 0;
                channel.sibilance.reset();
                channel.rumble.reset();
            }
            sample -= state.rumble * channel.rumble.low(sample);
            channel.high = sample - channel.sibilance.low(sample);
            channel.sample = sample;
            high_peak = std::max(high_peak, std::abs(channel.high));
        }

        const double deessing =
            ListeningGainCurves::deessing_db(state.sibilance.advance(high_peak), state.deess);
        reading.deessing_db = std::max(reading.deessing_db, static_cast<float>(deessing));
        const double high_gain = std::pow(10., -deessing / 20) - 1;
        for (auto& channel : state.channels) {
            channel.sample += high_gain * channel.high;
            full_peak = std::max(full_peak, std::abs(channel.sample));
        }

        const double compression =
            ListeningGainCurves::compression_db(state.full_band.advance(full_peak), state.compress);
        reading.compression_db = std::max(reading.compression_db, static_cast<float>(compression));
        const double full_gain = std::pow(10., -compression / 20);

        for (std::size_t index = 0; index < count; ++index) {
            const auto& channel = state.channels[index];
            const double output = channel.sample * full_gain;
            constexpr double limit = std::numeric_limits<float>::max();
            samples[offset + index] = static_cast<float>(std::clamp(output, -limit, limit));
        }
    }
    impl_->readings.publish(reading);
}

} // namespace wiola::audio
