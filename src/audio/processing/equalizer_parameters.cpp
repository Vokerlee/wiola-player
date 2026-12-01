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
#include <limits>
#include <numeric>
#include <stdexcept>

namespace wiola::audio {

namespace {

double amplitude(float db) noexcept
{
    return std::pow(10.0, static_cast<double>(db) / 20.0);
}

// Each interval sums section maxima over the same frequency range. Splitting the
// largest bound converges to the cascade peak instead of adding unrelated band peaks.
float cascade_peak_db(std::span<const BiquadCoefficients> coefficients) noexcept
{
    struct Interval {
        double first;
        double last;
        double bound;
    };

    constexpr pcm::StreamSpec normalized{.sample_rate = units::Frequency{2.0}, .num_channels = 1};
    constexpr double tolerance_db{0.05};
    // Fixed workspace bounds control-thread work and preserves allocation-free publication.
    std::array<Interval, 128> pending;
    std::size_t count{0};
    double observed{0.0};
    const auto inspect = [&](double first, double last) {
        const units::Frequency middle{std::midpoint(first, last)};
        double bound{0.0};
        double measured{0.0};
        for (const auto& section : coefficients) {
            bound += section.peak_db(normalized, units::Frequency{first}, units::Frequency{last})
                         .value_or(0.0);
            measured += section.response_db(normalized, middle).value_or(0.0);
        }
        observed = std::max(observed, measured);
        return Interval{first, last, bound};
    };
    const auto less = [](const Interval& lhs, const Interval& rhs) {
        return lhs.bound < rhs.bound;
    };
    const auto push = [&](Interval interval) {
        pending[count++] = interval;
        std::push_heap(pending.begin(), pending.begin() + count, less);
    };
    push(inspect(0.0, 1.0));
    while (count < pending.size() && pending.front().bound > observed + tolerance_db) {
        std::pop_heap(pending.begin(), pending.begin() + count, less);
        const auto interval = pending[--count];
        const auto middle = std::midpoint(interval.first, interval.last);
        push(inspect(interval.first, middle));
        push(inspect(middle, interval.last));
    }
    // Even at the work limit this remains an upper bound, not an undersampled estimate.
    const double peak = std::max(observed, pending.front().bound);
    if (peak <= 1e-7)
        return 0.0F;
    const auto rounded = static_cast<float>(peak);
    return rounded < peak ? std::nextafter(rounded, std::numeric_limits<float>::infinity())
                          : rounded;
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

    for (const auto& band : program.view()) {
        if (band.enabled && band.frequency <= spec_.sample_rate * config_.highest_band_share) {
            const auto peak = BiquadCoefficients::design(spec_, band).peak_db();

            if (!peak || !std::isfinite(*peak))
                return false;

            reserved_gain_db += std::max(0.0, *peak);
            if (reserved_gain_db > working_gain_db)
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
    std::array<BiquadCoefficients, EqualizerProgram::capacity> shaping;
    std::size_t shaping_count{0};

    for (std::size_t index = 0; index < program_.count; ++index) {
        if (!band_active(index))
            continue;

        const auto& band = program_.bands[index];
        const auto slot = prepared.num_bands++;
        prepared.identities[slot] = band.id;
        prepared.kinds[slot] = band.kind;
        prepared.coefficients[slot] = BiquadCoefficients::design(spec_, band);
        if (!band.uses_gain() || band.gain_db != 0.0F)
            shaping[shaping_count++] = prepared.coefficients[slot];
    }

    num_bands_ = prepared.num_bands;
    prepared.shaping = shaping_count != 0;
    preamp_db_ = -cascade_peak_db(std::span{shaping}.first(shaping_count));
    prepared.preamp = amplitude(preamp_db_);
    publication_.publish(prepared);
}

const EqualizerPublication::Bank& EqualizerParameters::acquire_for_processing() noexcept
{
    return publication_.acquire();
}

} // namespace wiola::audio
