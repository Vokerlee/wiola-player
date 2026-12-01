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
#include "cascade_peak.hpp"
#include "equalizer_parameters.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace wiola::audio {

namespace {

double amplitude(float db) noexcept
{
    return std::pow(10.0, static_cast<double>(db) / 20.0);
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
    prepare();
    publish();
}

void EqualizerParameters::configure(pcm::StreamSpec spec) noexcept
{
    spec_ = spec;

    prepare();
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
    const float gain = std::clamp(db, -limit, limit);

    if (program_.bands[index].gain_db == gain)
        return;

    auto candidate = program_;
    candidate.bands[index].gain_db = gain;
    static_cast<void>(apply_program(candidate));
}

float EqualizerParameters::band_gain(std::size_t index) const noexcept
{
    return index < program_.count ? program_.bands[index].gain_db : 0.0F;
}

void EqualizerParameters::set_enabled(bool enabled) noexcept
{
    if (program_.enabled == enabled)
        return;

    program_.enabled = enabled;
    publish();
}

std::optional<double> EqualizerParameters::response_db(units::Frequency frequency) const noexcept
{
    // The identity section validates the query even for a bypassed or empty cascade.
    auto response = BiquadCoefficients{}.response_db(spec_, frequency);

    if (!response || !program_.enabled)
        return response;

    *response = preamp_db_;

    for (const auto& coefficients : std::span{compiled_.coefficients}.first(compiled_.num_bands)) {
        const auto band = coefficients.response_db(spec_, frequency);
        if (!band)
            return std::nullopt;

        *response += *band;
    }

    return response;
}

bool EqualizerParameters::apply_program(const EqualizerProgram& program) noexcept
{
    if (program == program_)
        return true;

    if (!program.valid(config_.max_band_gain_db))
        return false;

    // Reserve room for every float-normal input throughout the double cascade, including
    // callback FTZ/DAZ mode. The 40 dB margin also leaves room for recursive state rounding.
    const double working_gain_db = 20.0 *
            std::log10(std::min(std::numeric_limits<double>::max() /
                    std::numeric_limits<float>::max(),
                std::numeric_limits<float>::min() / std::numeric_limits<double>::min())) -
        40.0;
    double reserved_gain_db{0.0};

    std::array<BiquadCoefficients, EqualizerProgram::capacity> coefficients;

    for (std::size_t index = 0; index < program.count; ++index) {
        const auto& band = program.bands[index];
        if (band.enabled && band.frequency <= spec_.sample_rate * config_.highest_band_share) {
            coefficients[index] = BiquadCoefficients::design(spec_, band);
            const auto peak = coefficients[index].peak_db();

            if (!peak || !std::isfinite(*peak))
                return false;

            reserved_gain_db += std::max(0.0, *peak);
            if (reserved_gain_db > working_gain_db)
                return false;
        }
    }

    program_ = program;
    prepare(coefficients);
    publish();

    return true;
}

bool EqualizerParameters::band_active(std::size_t index) const noexcept
{
    return index < program_.count && program_.bands[index].enabled &&
        program_.bands[index].frequency <= spec_.sample_rate * config_.highest_band_share;
}

void EqualizerParameters::prepare(std::span<const BiquadCoefficients> coefficients) noexcept
{
    EqualizerPublication::Bank prepared{};
    num_bands_ = 0;

    for (std::size_t index = 0; index < program_.count; ++index) {
        if (!band_active(index))
            continue;

        ++num_bands_;
        const auto& band = program_.bands[index];
        if (band.uses_gain() && band.gain_db == 0.0F)
            continue;

        const auto slot = prepared.num_bands++;
        prepared.identities[slot] = band.id;
        prepared.kinds[slot] = band.kind;
        prepared.coefficients[slot] =
            coefficients.empty() ? BiquadCoefficients::design(spec_, band) : coefficients[index];
    }

    preamp_db_ = -cascade_peak_db(std::span{prepared.coefficients}.first(prepared.num_bands));
    prepared.preamp = amplitude(preamp_db_);
    compiled_ = prepared;
}

void EqualizerParameters::publish() noexcept
{
    compiled_.enabled = program_.enabled;
    compiled_.generation = ++generation_;
    publication_.publish(compiled_);
}

const EqualizerPublication::Bank& EqualizerParameters::acquire_for_processing() noexcept
{
    return publication_.acquire();
}

} // namespace wiola::audio
