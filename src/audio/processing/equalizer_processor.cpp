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

void EqualizerProcessor::State::accept(const EqualizerPublication::Bank& bank) noexcept
{
    settings = bank;

    for (std::size_t index = 0; index < filters.size(); ++index) {
        filters[index].reset();
        filters[index].retune(settings.coefficients[index]);
    }
}

void EqualizerProcessor::State::process(std::span<double> samples) noexcept
{
    if (!settings.shaping || !settings.enabled)
        return;

    for (auto& sample : samples)
        sample *= settings.preamp;

    for (std::size_t index = 0; index < settings.num_bands; ++index)
        filters[index].process(samples);
}

void EqualizerProcessor::configure(pcm::StreamSpec spec)
{
    channels_ = spec.num_channels;
    scratch_.resize(2 * chunk_frames * channels_);
    const auto duration = spec.checked_frames_at(units::Time{transition_seconds});
    transition_frames_ = duration ? std::max(std::size_t{1}, duration->count()) : 1;

    for (auto& state : states_) {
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
            states_[active_ ^ 1].accept(bank);
            progress_ = 0;
            transitioning_ = true;
        }

        const auto frames = std::min(samples.size() / channels_,
            transitioning_ ? std::min(chunk_frames, transition_frames_ - progress_) : chunk_frames);
        auto output = samples.first(frames * channels_);
        auto current = std::span{scratch_}.first(output.size());
        std::ranges::copy(output, current.begin());
        states_[active_].process(current);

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

        std::ranges::transform(current, output.begin(),
            [](double sample) { return static_cast<float>(sample); });
        samples = samples.subspan(output.size());
    }
}

} // namespace wiola::audio
