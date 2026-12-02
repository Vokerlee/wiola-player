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

#pragma once

#include "equalizer_program.hpp"

#include <wiola/media/stream_spec.hpp>
#include <wiola/units.hpp>

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace wiola::audio {

/// What a second-order section multiplies by, divided through so that the leading denominator
/// term is one. The default is the section that leaves every sample as it found it.
struct BiquadCoefficients {
    double b0{1.0};
    double b1{0.0};
    double b2{0.0};
    double a1{0.0};
    double a2{0.0};

    /// A section that lifts or cuts `gain_db` around `center`, reaching less far to either side
    /// as `quality` rises. A rate or a quality that means nothing gives the section that does
    /// nothing.
    [[nodiscard]] static BiquadCoefficients peaking(pcm::StreamSpec spec, units::Frequency center,
        double quality, double gain_db) noexcept;

    [[nodiscard]] static BiquadCoefficients design(pcm::StreamSpec spec,
        const EqualizerBand& band) noexcept;

    /// Steady-state magnitude of the stored coefficients, evaluated in double precision.
    /// Accepts DC through Nyquist. Invalid rates, frequencies, coefficients or poles return
    /// nullopt; an exact response zero is negative infinity dB. Does not inspect filter history.
    [[nodiscard]] std::optional<double> response_db(pcm::StreamSpec spec,
        units::Frequency frequency) const noexcept;

    /// Maximum magnitude on the whole unit circle or a closed frequency interval.
    /// Interval extrema let headroom account for where sections actually overlap.
    [[nodiscard]] std::optional<double> peak_db() const noexcept;
    [[nodiscard]] std::optional<double> peak_db(pcm::StreamSpec spec, units::Frequency first,
        units::Frequency last) const noexcept;
};

/**
 * One second-order section, run over interleaved frames.
 *
 * `process` is called from the thread that feeds the device: it does not allocate, lock or block.
 * What it carries between calls is a pair of numbers per channel, so a block boundary is not
 * something a listener can hear the sound cross.
 */
class Biquad {
public:
    /// Takes what it multiplies by and how many channels it runs over. Forgets what it was
    /// carrying, so this is not for a stream already playing.
    void configure(BiquadCoefficients coefficients, std::size_t num_channels);

    /// Replaces coefficients while preserving history. The owning processor must implement
    /// transitions; retaining history alone is not a click-free retuning guarantee.
    void retune(BiquadCoefficients coefficients) noexcept;

    /// Remember an identity signal without writing its PCM; keeps only the last two frames.
    void observe_identity(std::span<const double> samples) noexcept;

    /// Seed a retuned section with actual past input/output samples, scaled for a new preamp.
    /// Both sections must already have the same prepared channel shape. Never allocates.
    void inherit_history(const Biquad& previous, double scale) noexcept;

    /// Insert a section after a signal which previously passed through an identity section.
    void inherit_output(const Biquad& previous, double scale) noexcept;

    /// Clear carried samples without changing coefficients or allocating history.
    void reset() noexcept;

    /// Shapes whole frames of `samples` in place.
    void process(std::span<float> samples) noexcept;
    void process(std::span<double> samples) noexcept;
    /// Shape only one interleaved channel; leave other samples and histories untouched.
    void process_channel(std::span<double> samples, std::size_t channel) noexcept;

private:
    template<typename Sample>
    void process_samples(std::span<Sample> samples,
        std::optional<std::size_t> channel = std::nullopt) noexcept;

    BiquadCoefficients coefficients_;

    struct History {
        double first{0.0}, second{0.0};
        double input{0.0}, previous_input{0.0};
        double output{0.0}, previous_output{0.0};
    };

    void rebuild(History& history) noexcept;
    std::vector<History> carried_;
    std::size_t num_channels_{0};
};

} // namespace wiola::audio
