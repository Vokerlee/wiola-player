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

#include "equalizer_parameters.hpp"
#include "equalizer_processor.hpp"

#include <algorithm>
#include <cmath>

namespace wiola::audio {

EqualizerProcessor::EqualizerProcessor(EqualizerParameters& parameters) noexcept
    : parameters_{parameters}
{
}

void EqualizerProcessor::State::accept(const EqualizerPublication::Bank& bank,
    const State* previous) noexcept
{
    settings = bank;
    if (previous)
        input_history.inherit_history(previous->input_history, 1.0);
    else
        input_history.reset();

    const bool retain = previous && previous->settings.enabled && previous->settings.num_bands != 0;
    const double scale = retain ? settings.preamp / previous->settings.preamp : settings.preamp;

    for (std::size_t index = 0; index < settings.num_bands; ++index) {
        auto& filter = filters[index];
        filter.retune(settings.coefficients[index]);
        std::size_t old_index{0};

        if (retain) {
            const auto matches = [&](std::size_t candidate) {
                return settings.tones[index] == previous->settings.tones[candidate] &&
                    settings.identities[index] == previous->settings.identities[candidate] &&
                    settings.kinds[index] == previous->settings.kinds[candidate] &&
                    (settings.channels[index] == previous->settings.channels[candidate] ||
                        !previous->settings.channels[candidate]);
            };
            if (index < previous->settings.num_bands && matches(index))
                old_index = index;
            else {
                while (old_index < previous->settings.num_bands && !matches(old_index))
                    ++old_index;
            }
        }

        if (retain && old_index < previous->settings.num_bands)
            filter.inherit_history(previous->filters[old_index], scale);
        else if (previous) {
            const Biquad* upstream = &input_history;
            for (std::size_t preceding = index; preceding > 0; --preceding) {
                const auto target = settings.channels[preceding - 1];
                if (!target || target == settings.channels[index]) {
                    upstream = &filters[preceding - 1];
                    break;
                }
            }
            filter.inherit_output(*upstream, upstream == &input_history ? settings.preamp : 1.0);
        } else
            filter.reset();
    }
}

void EqualizerProcessor::State::process(std::span<double> samples) noexcept
{
    input_history.observe_identity(samples);

    if (settings.num_bands == 0 || !settings.enabled)
        return;

    for (auto& sample : samples)
        sample *= settings.preamp;

    for (std::size_t index = 0; index < settings.num_bands; ++index) {
        if (settings.channels[index])
            filters[index].process_channel(samples, *settings.channels[index]);
        else
            filters[index].process(samples);
    }
}

void EqualizerProcessor::configure(pcm::StreamSpec spec)
{
    channels_ = spec.num_channels;
    protection_.configure(spec);
    scratch_.resize(2 * chunk_frames * channels_);
    const auto duration = spec.checked_frames_at(units::Time{transition_seconds});
    transition_frames_ = duration ? std::max(std::size_t{1}, duration->count()) : 1;

    for (auto& state : states_) {
        state.input_history.configure({}, channels_);
        state.filters.resize(EqualizerProgram::capacity *
                std::max(std::size_t{1}, std::min(channels_, EqualizerProgram::max_channels)) +
            ToneSettings::count);

        for (auto& filter : state.filters)
            filter.configure({}, channels_);
    }

    reset();
}

void EqualizerProcessor::reset() noexcept
{
    const auto& bank = parameters_.acquire_for_processing();

    for (auto& state : states_)
        state.accept(bank);

    protection_.reset();
    reduction_.store(0, std::memory_order_relaxed);
    active_ = 0;
    progress_ = 0;
    transitioning_ = false;
}

void EqualizerProcessor::process(std::span<float> samples) noexcept
{
    if (channels_ == 0 || samples.size() < channels_)
        return;

    const auto bank = parameters_.acquire_for_processing();
    samples = samples.first(samples.size() - samples.size() % channels_);

    while (!samples.empty()) {
        if (!transitioning_ && bank.generation != states_[active_].settings.generation) {
            states_[active_ ^ 1].accept(bank, &states_[active_]);
            progress_ = 0;
            transitioning_ = true;
        }

        const auto frames = std::min(samples.size() / channels_,
            transitioning_ ? std::min(chunk_frames, transition_frames_ - progress_) : chunk_frames);
        auto output = samples.first(frames * channels_);
        auto current = std::span{scratch_}.first(output.size());
        std::ranges::copy(output, current.begin());
        states_[active_].process(current);

        const bool protect = states_[active_].settings.preserve_volume ||
            (transitioning_ && states_[active_ ^ 1].settings.preserve_volume);
        if (transitioning_) {
            auto candidate = std::span{scratch_}.subspan(chunk_frames * channels_, output.size());
            std::ranges::copy(output, candidate.begin());
            states_[active_ ^ 1].process(candidate);

            for (std::size_t frame = 0; frame < frames; ++frame) {
                const double mix = static_cast<double>(progress_ + frame + 1) /
                    static_cast<double>(transition_frames_);

                for (std::size_t channel = 0; channel < channels_; ++channel) {
                    const auto index = frame * channels_ + channel;
                    current[index] += mix * (candidate[index] - current[index]);
                }
            }

            progress_ += frames;
            if (progress_ == transition_frames_) {
                active_ ^= 1;
                transitioning_ = false;
            }
        }

        if (protect)
            protection_.process(current);
        else
            protection_.reset();
        reduction_.store(protection_.reduction_db(), std::memory_order_relaxed);

        std::ranges::transform(current, output.begin(),
            [](double sample) { return static_cast<float>(sample); });
        samples = samples.subspan(output.size());
    }
}

} // namespace wiola::audio
