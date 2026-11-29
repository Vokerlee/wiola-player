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

#include "biquad.hpp"
#include "equalizer_parameters.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace wiola::audio {

namespace {

float amplitude(float db) noexcept
{
    return static_cast<float>(std::pow(10.0, static_cast<double>(db) / 20.0));
}

} // namespace

EqualizerParameters::EqualizerParameters(pcm::StreamSpec spec, EqualizerConfig config)
    : config_{config}
    , program_{EqualizerProgram::graphic(config.layout)}
{
    if (!config_.valid())
        throw std::invalid_argument{"invalid equalizer configuration"};

    configure(spec);
}

void EqualizerParameters::adopt_settings(const EqualizerParameters& active) noexcept
{
    program_ = active.program_;
    publish();
}

void EqualizerParameters::configure(pcm::StreamSpec spec) noexcept
{
    spec_ = spec;

    publish();
}

units::Frequency EqualizerParameters::band_center(std::size_t index) const noexcept
{
    return index < program_.count ? program_.bands[index].frequency : units::Frequency{};
}

void EqualizerParameters::set_band_gain(std::size_t index, float db) noexcept
{
    if (index >= program_.count || !std::isfinite(db))
        return;

    const float limit{config_.max_band_gain_db};
    program_.bands[index].gain_db = std::clamp(db, -limit, limit);
    publish();
}

float EqualizerParameters::band_gain(std::size_t index) const noexcept
{
    return index < program_.count ? program_.bands[index].gain_db : 0.0F;
}

void EqualizerParameters::set_enabled(bool enabled) noexcept
{
    program_.enabled = enabled;
    publish();
}

std::optional<double> EqualizerParameters::response_db(units::Frequency frequency) const noexcept
{
    // The identity section validates the query even for a bypassed or empty cascade.
    auto response = BiquadCoefficients{}.response_db(spec_, frequency);

    if (!response || !program_.enabled)
        return response;

    *response = 20.0 * std::log10(static_cast<double>(amplitude(preamp_db_)));

    for (std::size_t index = 0; index < program_.count; ++index) {
        const auto& authored = program_.bands[index];

        if (!band_active(index) || (authored.uses_gain() && authored.gain_db == 0.0F))
            continue;

        const auto coefficients = BiquadCoefficients::design(spec_, authored);
        const auto band = coefficients.response_db(spec_, frequency);

        if (!band)
            return std::nullopt;

        *response += *band;
    }

    return response;
}

bool EqualizerParameters::apply_program(const EqualizerProgram& program) noexcept
{
    if (!program.valid(config_.max_band_gain_db))
        return false;

    for (const auto& band : program.view()) {
        if (band.enabled && band.frequency <= spec_.sample_rate * config_.highest_band_share) {
            const auto peak = BiquadCoefficients::design(spec_, band).peak_db();

            if (!peak || !std::isfinite(*peak))
                return false;
        }
    }

    program_ = program;
    publish();

    return true;
}

bool EqualizerParameters::band_active(std::size_t index) const noexcept
{
    return index < program_.count && program_.bands[index].enabled &&
        program_.bands[index].frequency <= spec_.sample_rate * config_.highest_band_share;
}

void EqualizerParameters::publish() noexcept
{
    EqualizerPublication::Bank prepared{};
    prepared.enabled = program_.enabled;
    prepared.generation = ++generation_;
    float lifted{0.0F};

    for (std::size_t index = 0; index < program_.count; ++index) {
        if (!band_active(index))
            continue;

        const auto& band = program_.bands[index];
        const auto slot = prepared.num_bands++;
        prepared.coefficients[slot] = BiquadCoefficients::design(spec_, band);
        const auto peak = prepared.coefficients[slot].peak_db();
        // Sum section maxima: conservative for overlapping or separated resonances alike.
        if (peak && *peak > 1e-7)
            lifted += static_cast<float>(*peak);
        prepared.shaping = prepared.shaping || !band.uses_gain() || band.gain_db != 0.0F;
    }

    num_bands_ = prepared.num_bands;
    preamp_db_ = -lifted;
    prepared.preamp = amplitude(preamp_db_);
    publication_.publish(prepared);
}

const EqualizerPublication::Bank& EqualizerParameters::acquire_for_processing() noexcept
{
    return publication_.acquire();
}

} // namespace wiola::audio
