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

#include "equalizer_control.hpp"

#include <wiola/audio/equalizer_audition.hpp>

#include <algorithm>
#include <cmath>
#include <utility>

namespace wiola::app {

EqualizerControl::EqualizerControl(app::PlaybackService& equalizer,
    PlaybackSettingsWriter& settings, EqualizerPresets* presets)
    : equalizer_{equalizer}
    , settings_{settings}
    , history_{EqualizerWorkspace::from_settings(equalizer.equalizer_settings())}
    , presets_{presets}
{
    static_cast<void>(equalizer_.apply_equalizer_settings(workspace().effective_settings()));
    equalizer_.configure_comparison(workspace());
}

void EqualizerControl::apply_restored(bool enabled, std::span<const float> gains)
{
    equalizer_.set_equalizer_enabled(enabled);

    // Every band the layout names, not only those this format can carry: a band left out now is
    // still set for the track that can.
    for (std::size_t index = 0; index < equalizer_.equalizer_config().layout.count; ++index)
        equalizer_.set_equalizer_band(index, index < gains.size() ? gains[index] : 0.0F);

    history_ = EqualizerHistory{EqualizerWorkspace::from_settings(equalizer_.equalizer_settings())};
    static_cast<void>(equalizer_.apply_equalizer_settings(workspace().effective_settings()));
    equalizer_.configure_comparison(workspace());
}

void EqualizerControl::apply_restored(const PlayerSettings& settings)
{
    if (settings.equalizer_workspace && settings.equalizer_workspace->valid(max_band_gain()) &&
        equalizer_.apply_equalizer_settings(settings.equalizer_workspace->effective_settings())) {
        history_ = EqualizerHistory{*settings.equalizer_workspace};
        equalizer_.configure_comparison(workspace());
        return;
    }

    if ((settings.equalizer_settings &&
            equalizer_.apply_equalizer_settings(*settings.equalizer_settings)) ||
        (settings.equalizer_program &&
            equalizer_.apply_equalizer_program(*settings.equalizer_program))) {
        history_ =
            EqualizerHistory{EqualizerWorkspace::from_settings(equalizer_.equalizer_settings())};
        static_cast<void>(equalizer_.apply_equalizer_settings(workspace().effective_settings()));
        equalizer_.configure_comparison(workspace());
        return;
    }

    apply_restored(settings.equalizer_enabled, settings.band_gains);
}

const EqualizerWorkspace& EqualizerControl::workspace() const noexcept
{
    return history_.workspace();
}

audio::EqualizerMode EqualizerControl::mode() const noexcept
{
    return audio::equalizer_mode(stream_spec());
}

const EqualizerComparison& EqualizerControl::comparison() const noexcept
{
    return workspace().modes[static_cast<std::size_t>(mode())];
}

bool EqualizerControl::independent() const noexcept
{
    return comparison().program().independent;
}

std::size_t EqualizerControl::channel() const noexcept
{
    return std::min(channels_[static_cast<std::size_t>(mode())],
        std::max(std::size_t{1}, stream_spec().num_channels) - 1);
}

void EqualizerControl::select_channel(std::size_t channel)
{
    end_audition();
    if (channel < std::min(stream_spec().num_channels, audio::EqualizerProgram::max_channels)) {
        finish_edit();
        channels_[static_cast<std::size_t>(mode())] = channel;
    }
}

audio::EqualizerProgram EqualizerControl::program() const noexcept
{
    const auto full = equalizer_.equalizer_program();
    if (!full.independent && std::ranges::none_of(full.view(), [](const auto& band) {
            return band.channel.has_value();
        }))
        return full;

    audio::EqualizerProgram route;
    route.enabled = full.enabled;
    route.tones = full.tones;
    const auto target = full.independent ? std::optional{channel()} : std::nullopt;

    for (auto band : full.view()) {
        if (band.channel == target) {
            band.channel.reset();
            route.bands[route.count++] = band;
        }
    }

    return route;
}

bool EqualizerControl::commit(EqualizerHistory proposed)
{
    const auto values = proposed.workspace().effective_settings();
    if (!equalizer_.apply_equalizer_settings(values))
        return false;

    // Keep audible state undoable even if persistence fails. The window reports the failure.
    history_ = std::move(proposed);
    equalizer_.configure_comparison(workspace());
    if (!history_.grouped())
        settings_.write_equalizer_workspace(workspace());
    return true;
}

bool EqualizerControl::replace_program(audio::EqualizerProgram program)
{
    if (!program.valid(max_band_gain()))
        return false;

    auto proposed = history_;
    auto state = comparison();
    state.versions[state.active] =
        std::make_shared<const audio::EqualizerProgram>(std::move(program));
    proposed.replace(mode(), std::move(state));
    return commit(std::move(proposed));
}

bool EqualizerControl::apply_program(const audio::EqualizerProgram& route)
{
    if (route.count > audio::EqualizerProgram::capacity || route.independent ||
        !route.valid(max_band_gain()) || std::ranges::any_of(route.view(), [](const auto& band) {
            return band.channel.has_value();
        }))
        return false;

    auto full = comparison().program();
    if (!full.independent && std::ranges::none_of(full.view(), [](const auto& band) {
            return band.channel.has_value();
        }))
        return replace_program(route);

    const auto target = full.independent ? std::optional{channel()} : std::nullopt;
    audio::EqualizerProgram replacement;
    replacement.enabled = route.enabled;
    replacement.tones = route.tones;
    replacement.independent = full.independent;

    for (const auto& band : full.view()) {
        if (band.channel != target)
            replacement.bands[replacement.count++] = band;
    }

    for (auto band : route.view()) {
        band.channel = target;
        replacement.bands[replacement.count++] = band;
    }

    return replace_program(std::move(replacement));
}

bool EqualizerControl::band_active(std::size_t index) const noexcept
{
    const auto full = equalizer_.equalizer_program();
    const auto target = full.independent ? std::optional{channel()} : std::nullopt;
    std::size_t row{};

    for (std::size_t slot = 0; slot < full.count; ++slot) {
        if (full.bands[slot].channel == target && row++ == index)
            return equalizer_.equalizer_band_active(slot);
    }

    return false;
}

bool EqualizerControl::set_independent(bool independent)
{
    auto full = comparison().program();
    if (independent && stream_spec().num_channels > audio::EqualizerProgram::max_channels)
        return false;

    if (independent && std::ranges::none_of(full.view(), [](const auto& band) {
            return band.channel.has_value();
        })) {
        const auto linked = full;
        for (std::size_t channel = 0; channel < stream_spec().num_channels; ++channel) {
            for (auto band : linked.view()) {
                band.channel = channel;
                full.bands[full.count++] = band;
            }
        }
    }

    full.independent = independent;
    return replace_program(std::move(full));
}

bool EqualizerControl::set_options(bool preserve_volume, bool match_loudness)
{
    end_audition();
    finish_edit();
    auto proposed = history_;
    proposed.set_options(preserve_volume, match_loudness);
    return commit(std::move(proposed));
}

bool EqualizerControl::reset()
{
    end_audition();
    finish_edit();
    auto proposed = history_;
    auto flat = std::make_shared<const audio::EqualizerProgram>(
        audio::EqualizerProgram::graphic(equalizer_.equalizer_config().layout)
    );
    proposed.replace(mode(),
        EqualizerComparison{
            .versions = {flat, flat}
    });
    return commit(std::move(proposed));
}

bool EqualizerControl::audition(audio::EqualizerBandId id) noexcept
{
    end_audition();
    const auto route = program();
    const auto found = std::ranges::find(route.view(), id, &audio::EqualizerBand::id);
    if (found == route.view().end())
        return false;

    const auto preview =
        audio::make_band_audition(*found, stream_spec(), equalizer_.equalizer_config());
    return preview && equalizer_.preview_equalizer_program(*preview);
}

void EqualizerControl::end_audition() noexcept
{
    equalizer_.cancel_equalizer_preview();
}

bool EqualizerControl::auditioning() const noexcept
{
    return equalizer_.equalizer_previewing();
}

bool EqualizerControl::can_undo() const noexcept
{
    return history_.can_undo(mode());
}

bool EqualizerControl::can_redo() const noexcept
{
    return history_.can_redo(mode());
}

bool EqualizerControl::undo()
{
    end_audition();
    auto proposed = history_;
    return proposed.undo(mode()) && commit(std::move(proposed));
}

bool EqualizerControl::redo()
{
    end_audition();
    auto proposed = history_;
    return proposed.redo(mode()) && commit(std::move(proposed));
}

void EqualizerControl::begin_edit()
{
    history_.begin(mode());
}

void EqualizerControl::finish_edit()
{
    if (history_.finish())
        settings_.write_equalizer_workspace(workspace());
}

std::size_t EqualizerControl::comparison_slot() const noexcept
{
    return comparison().active;
}

bool EqualizerControl::select_comparison(std::size_t slot)
{
    if (slot >= 2)
        return false;
    auto proposed = history_;
    auto state = comparison();
    state.active = slot;
    proposed.replace(mode(), std::move(state));
    return commit(std::move(proposed));
}

bool EqualizerControl::copy_comparison()
{
    auto proposed = history_;
    auto state = comparison();
    state.versions[1 - state.active] = state.versions[state.active];
    proposed.replace(mode(), std::move(state));
    return commit(std::move(proposed));
}

bool EqualizerControl::load_preset(const audio::EqualizerProgram& program)
{
    finish_edit();
    return replace_program(program);
}

pcm::StreamSpec EqualizerControl::stream_spec() const noexcept
{
    return equalizer_.equalizer_stream_spec();
}

std::optional<double> EqualizerControl::response_db(units::Frequency frequency) const noexcept
{
    return equalizer_.equalizer_response_db(frequency, channel());
}

void EqualizerControl::set_spectrum_smoothing(bool enabled) noexcept
{
    equalizer_.set_spectrum_smoothing(enabled);
}

bool EqualizerControl::set_spectrum_enabled(bool enabled) noexcept
{
    return equalizer_.set_spectrum_enabled(enabled);
}

std::shared_ptr<const SpectrumSnapshot> EqualizerControl::spectrum() const noexcept
{
    return equalizer_.spectrum();
}

void EqualizerControl::set_enabled(bool enabled)
{
    auto route = program();
    route.enabled = enabled;
    static_cast<void>(apply_program(route));
}

void EqualizerControl::set_band_gain(std::size_t index, float db)
{
    auto route = program();
    if (index >= route.count || !std::isfinite(db))
        return;

    route.bands[index].gain_db = std::clamp(db, -max_band_gain(), max_band_gain());
    static_cast<void>(apply_program(route));
}

bool EqualizerControl::enabled() const noexcept
{
    return equalizer_.equalizer_enabled();
}

EqualizerReadings EqualizerControl::readings() noexcept
{
    return equalizer_.equalizer_readings();
}

float EqualizerControl::preamp() const noexcept
{
    return equalizer_.equalizer_preamp();
}

float EqualizerControl::max_band_gain() const noexcept
{
    return equalizer_.equalizer_config().max_band_gain_db;
}

float EqualizerControl::band_gain(std::size_t index) const noexcept
{
    const auto route = program();
    return index < route.count ? route.bands[index].gain_db : 0.0F;
}

std::size_t EqualizerControl::num_bands() const noexcept
{
    return program().count;
}

units::Frequency EqualizerControl::band_center(std::size_t index) const noexcept
{
    const auto route = program();
    return index < route.count ? route.bands[index].frequency : units::Frequency{};
}

} // namespace wiola::app
