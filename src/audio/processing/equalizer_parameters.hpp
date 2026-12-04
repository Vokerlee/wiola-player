/**
 * @file
 * @brief Live equalizer settings and prepared coefficient banks.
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

#include "equalizer_config.hpp"
#include "equalizer_publication.hpp"
#include "equalizer_settings.hpp"

#include <wiola/media/stream_spec.hpp>
#include <wiola/units.hpp>

#include <array>
#include <cstddef>
#include <optional>
#include <span>

namespace wiola::audio {

/**
 * Listener-owned equalizer settings. One control thread writes and reads this object; the
 * processing thread receives complete immutable banks through `EqualizerProcessor`.
 */
class EqualizerParameters {
public:
    /// Owns a small immutable policy value, independent of the caller's configuration lifetime.
    EqualizerParameters(pcm::StreamSpec spec, EqualizerConfig config);

    EqualizerParameters(const EqualizerParameters&) = delete;
    EqualizerParameters& operator=(const EqualizerParameters&) = delete;
    EqualizerParameters(EqualizerParameters&&) = delete;
    EqualizerParameters& operator=(EqualizerParameters&&) = delete;

    /// Copies accepted control settings into a newly prepared stream, without copying
    /// publication ownership or processing history. Each object retains its own immutable policy
    /// snapshot.
    void adopt_settings(const EqualizerParameters& active) noexcept;

    [[nodiscard]] std::size_t num_bands() const noexcept { return num_bands_; }

    [[nodiscard]] const EqualizerProgram& program() const noexcept
    {
        return settings_.for_stream(spec_);
    }

    [[nodiscard]] const EqualizerSettings& settings() const noexcept { return settings_; }

    [[nodiscard]] bool apply_settings(const EqualizerSettings& settings) noexcept;

    [[nodiscard]] bool apply_program(const EqualizerProgram& program) noexcept;
    [[nodiscard]] bool preview_program(const EqualizerProgram& program) noexcept;
    void cancel_preview() noexcept;

    [[nodiscard]] bool previewing() const noexcept { return preview_.has_value(); }

    [[nodiscard]] bool band_active(std::size_t index) const noexcept;

    [[nodiscard]] pcm::StreamSpec stream_spec() const noexcept { return spec_; }

    [[nodiscard]] units::Frequency band_center(std::size_t index) const noexcept;

    void set_band_gain(std::size_t index, float db) noexcept;
    [[nodiscard]] float band_gain(std::size_t index) const noexcept;

    [[nodiscard]] float preamp() const noexcept { return preamp_db_; }

    [[nodiscard]] std::optional<double> response_db(units::Frequency frequency,
        std::size_t channel = 0) const noexcept;

    void set_enabled(bool enabled) noexcept;

    [[nodiscard]] bool enabled() const noexcept { return program().enabled; }

private:
    [[nodiscard]] const EqualizerProgram& render_program() const noexcept;
    [[nodiscard]] bool compile(const EqualizerProgram& program, bool preview,
        bool force = false) noexcept;
    [[nodiscard]] bool active(const EqualizerProgram& program, std::size_t index) const noexcept;
    void configure(pcm::StreamSpec spec) noexcept;
    void prepare(std::span<const BiquadCoefficients> coefficients = {}) noexcept;
    void publish() noexcept;
    [[nodiscard]] const EqualizerPublication::Bank& acquire_for_processing() noexcept;

    const EqualizerConfig config_;
    pcm::StreamSpec spec_{};
    std::size_t num_bands_{0};
    EqualizerSettings settings_;
    std::optional<EqualizerProgram> preview_;
    float preamp_db_{0.0F};

    std::uint64_t generation_{0};
    EqualizerPublication::Bank compiled_{};
    EqualizerPublication publication_;

    friend class EqualizerProcessor;
};

} // namespace wiola::audio
