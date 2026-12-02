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

#include <cmath>

namespace wiola::app {

EqualizerControl::EqualizerControl(app::PlaybackService& equalizer,
    PlaybackSettingsWriter& settings) noexcept
    : equalizer_{equalizer}
    , settings_{settings}
{
}

void EqualizerControl::apply_restored(bool enabled, std::span<const float> gains) noexcept
{
    equalizer_.set_equalizer_enabled(enabled);

    // Every band the layout names, not only those this format can carry: a band left out now is
    // still set for the track that can.
    for (std::size_t index = 0; index < equalizer_.equalizer_config().layout.count; ++index)
        equalizer_.set_equalizer_band(index, index < gains.size() ? gains[index] : 0.0F);
}

void EqualizerControl::apply_restored(const PlayerSettings& settings) noexcept
{
    if (settings.equalizer_settings &&
        equalizer_.apply_equalizer_settings(*settings.equalizer_settings))
        return;

    if (settings.equalizer_program &&
        equalizer_.apply_equalizer_program(*settings.equalizer_program))
        return;

    apply_restored(settings.equalizer_enabled, settings.band_gains);
}

audio::EqualizerProgram EqualizerControl::program() const noexcept
{
    return equalizer_.equalizer_program();
}

bool EqualizerControl::apply_program(const audio::EqualizerProgram& program)
{
    if (!equalizer_.apply_equalizer_program(program))
        return false;

    settings_.write_equalizer_settings(equalizer_.equalizer_settings());
    return true;
}

bool EqualizerControl::band_active(std::size_t index) const noexcept
{
    return equalizer_.equalizer_band_active(index);
}

pcm::StreamSpec EqualizerControl::stream_spec() const noexcept
{
    return equalizer_.equalizer_stream_spec();
}

std::optional<double> EqualizerControl::response_db(units::Frequency frequency) const noexcept
{
    return equalizer_.equalizer_response_db(frequency);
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
    equalizer_.set_equalizer_enabled(enabled);
    settings_.write_equalizer_settings(equalizer_.equalizer_settings());
}

void EqualizerControl::set_band_gain(std::size_t index, float db)
{
    if (index >= equalizer_.equalizer_program().count || !std::isfinite(db))
        return;

    equalizer_.set_equalizer_band(index, db);
    settings_.write_equalizer_settings(equalizer_.equalizer_settings());
}

bool EqualizerControl::enabled() const noexcept
{
    return equalizer_.equalizer_enabled();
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
    return equalizer_.equalizer_band(index);
}

std::size_t EqualizerControl::num_bands() const noexcept
{
    return equalizer_.num_equalizer_bands();
}

units::Frequency EqualizerControl::band_center(std::size_t index) const noexcept
{
    return equalizer_.equalizer_band_center(index);
}

} // namespace wiola::app
