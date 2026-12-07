/**
 * @file
 * @brief The equalizer as the window drives it.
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

#include "equalizer_history.hpp"
#include "equalizer_presets.hpp"
#include "playback_service.hpp"
#include "playback_settings.hpp"

#include <wiola/foundation/owner_thread_lifetime.hpp>
#include <wiola/units.hpp>

#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <span>

namespace wiola::app {

/// Settings applied to `equalizer` and kept for the runs after this one. Nothing else may set
/// them, or what they are set to is not what comes back.
class EqualizerControl {
public:
    using Handle = core::OwnerThreadLifetime<EqualizerControl>::Observation;

    [[nodiscard]] Handle handle() const noexcept { return lifetime_.observe(); }

    EqualizerControl(const EqualizerControl&) = delete;
    EqualizerControl& operator=(const EqualizerControl&) = delete;

    EqualizerControl(app::PlaybackService& equalizer, PlaybackSettingsWriter& settings,
        EqualizerPresets* presets = nullptr);

    /// Applies startup values for every layout band without writing them back. Missing gains are
    /// flat, and the domain applies its own gain bounds.
    void apply_restored(bool enabled, std::span<const float> gains);

    void apply_restored(const PlayerSettings& settings);

    [[nodiscard]] audio::EqualizerProgram program() const noexcept;
    [[nodiscard]] bool apply_program(const audio::EqualizerProgram& program);
    [[nodiscard]] bool band_active(std::size_t index) const noexcept;
    [[nodiscard]] pcm::StreamSpec stream_spec() const noexcept;
    [[nodiscard]] std::optional<double> response_db(units::Frequency frequency) const noexcept;
    [[nodiscard]] bool set_spectrum_enabled(bool enabled) noexcept;
    void set_spectrum_smoothing(bool enabled) noexcept;
    [[nodiscard]] std::shared_ptr<const SpectrumSnapshot> spectrum() const noexcept;

    [[nodiscard]] EqualizerPresets* presets() const noexcept { return presets_; }

    [[nodiscard]] const EqualizerWorkspace& workspace() const noexcept;
    [[nodiscard]] audio::EqualizerMode mode() const noexcept;
    [[nodiscard]] bool independent() const noexcept;
    [[nodiscard]] std::size_t channel() const noexcept;
    void select_channel(std::size_t channel);
    [[nodiscard]] bool set_independent(bool independent);
    [[nodiscard]] bool reset();
    [[nodiscard]] bool set_options(bool preserve_volume, bool match_loudness);
    [[nodiscard]] bool audition(audio::EqualizerBandId id) noexcept;
    void end_audition() noexcept;
    [[nodiscard]] bool auditioning() const noexcept;
    [[nodiscard]] bool can_undo() const noexcept;
    [[nodiscard]] bool can_redo() const noexcept;
    [[nodiscard]] bool undo();
    [[nodiscard]] bool redo();
    void begin_edit();
    void finish_edit();
    [[nodiscard]] std::size_t comparison_slot() const noexcept;
    [[nodiscard]] bool select_comparison(std::size_t slot);
    [[nodiscard]] bool copy_comparison();
    [[nodiscard]] bool load_preset(const audio::EqualizerProgram& program);

    void set_enabled(bool enabled);
    void set_band_gain(std::size_t index, float db);

    [[nodiscard]] bool enabled() const noexcept;
    /// The cut the equalizer took to make room for what its bands add.
    [[nodiscard]] float preamp() const noexcept;
    [[nodiscard]] EqualizerReadings readings() noexcept;
    [[nodiscard]] float max_band_gain() const noexcept;
    [[nodiscard]] float band_gain(std::size_t index) const noexcept;
    [[nodiscard]] std::size_t num_bands() const noexcept;
    [[nodiscard]] units::Frequency band_center(std::size_t index) const noexcept;

    [[nodiscard]] bool writes_are_durable() const noexcept
    {
        return settings_.writes_are_durable();
    }

private:
    [[nodiscard]] bool commit(EqualizerHistory proposed);
    [[nodiscard]] bool replace_program(audio::EqualizerProgram program);
    [[nodiscard]] const EqualizerComparison& comparison() const noexcept;

    app::PlaybackService& equalizer_;
    PlaybackSettingsWriter& settings_;
    EqualizerHistory history_;
    EqualizerPresets* presets_;
    std::array<std::size_t, audio::EqualizerSettings::mode_count> channels_{};
    core::OwnerThreadLifetime<EqualizerControl> lifetime_{*this};
};

} // namespace wiola::app
