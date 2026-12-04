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
    , settings_{EqualizerSettings::defaults(config.layout)}
{
    if (!config_.valid())
        throw std::invalid_argument{"invalid equalizer configuration"};

    settings_.per_layout = false;
    configure(spec);
}

void EqualizerParameters::adopt_settings(const EqualizerParameters& active) noexcept
{
    preview_.reset();
    settings_ = active.settings_;
    prepare();
    publish();
}

void EqualizerParameters::configure(pcm::StreamSpec spec) noexcept
{
    preview_.reset();
    spec_ = spec;

    prepare();
    publish();
}

units::Frequency EqualizerParameters::band_center(std::size_t index) const noexcept
{
    return index < program().count ? program().bands[index].frequency : units::Frequency{};
}

void EqualizerParameters::set_band_gain(std::size_t index, float db) noexcept
{
    if (index >= program().count || !std::isfinite(db))
        return;

    const float limit{config_.max_band_gain_db};
    const float gain = std::clamp(db, -limit, limit);

    if (program().bands[index].gain_db == gain) {
        cancel_preview();
        return;
    }

    auto candidate = program();
    candidate.bands[index].gain_db = gain;
    static_cast<void>(apply_program(candidate));
}

float EqualizerParameters::band_gain(std::size_t index) const noexcept
{
    return index < program().count ? program().bands[index].gain_db : 0.0F;
}

void EqualizerParameters::set_enabled(bool enabled) noexcept
{
    if (program().enabled == enabled && !preview_)
        return;

    settings_.for_stream(spec_).enabled = enabled;
    if (preview_)
        cancel_preview();
    else
        publish();
}

std::optional<double> EqualizerParameters::response_db(units::Frequency frequency,
    std::size_t channel) const noexcept
{
    // The identity section validates the query even for a bypassed or empty cascade.
    auto response = BiquadCoefficients{}.response_db(spec_, frequency);

    if (!response || channel >= spec_.num_channels)
        return std::nullopt;

    if (!render_program().enabled)
        return response;

    *response = preamp_db_;

    for (std::size_t index = 0; index < compiled_.num_bands; ++index) {
        if (compiled_.channels[index] && *compiled_.channels[index] != channel)
            continue;

        const auto band = compiled_.coefficients[index].response_db(spec_, frequency);
        if (!band)
            return std::nullopt;

        *response += *band;
    }

    return response;
}

bool EqualizerParameters::apply_settings(const EqualizerSettings& settings) noexcept
{
    if (!settings.valid(config_.max_band_gain_db))
        return false;

    const bool previous = settings_.preserve_volume;
    settings_.preserve_volume = settings.preserve_volume;
    if (!compile(settings.for_stream(spec_), false, previous != settings.preserve_volume)) {
        settings_.preserve_volume = previous;
        return false;
    }

    settings_ = settings;
    return true;
}

bool EqualizerParameters::apply_program(const EqualizerProgram& program) noexcept
{
    return compile(program, false);
}

bool EqualizerParameters::preview_program(const EqualizerProgram& program) noexcept
{
    return compile(program, true);
}

const EqualizerProgram& EqualizerParameters::render_program() const noexcept
{
    return preview_ ? *preview_ : program();
}

void EqualizerParameters::cancel_preview() noexcept
{
    if (!preview_)
        return;

    preview_.reset();
    prepare();
    publish();
}

bool EqualizerParameters::compile(const EqualizerProgram& program, bool preview,
    bool force) noexcept
{
    if (!force && !preview && !preview_ && program == this->program())
        return true;

    if (!program.valid(config_.max_band_gain_db) ||
        (program.independent && spec_.num_channels > EqualizerProgram::max_channels))
        return false;

    // Reserve room for every float-normal input throughout the double cascade, including
    // callback FTZ/DAZ mode. The 40 dB margin also leaves room for recursive state rounding.
    const double working_gain_db = 20.0 *
            std::log10(std::min(std::numeric_limits<double>::max() /
                    std::numeric_limits<float>::max(),
                std::numeric_limits<float>::min() / std::numeric_limits<double>::min())) -
        40.0;
    std::array<double, EqualizerProgram::max_channels> reserved_gain_db{};

    std::array<BiquadCoefficients, EqualizerProgram::storage_capacity> coefficients;

    for (std::size_t index = 0; index < program.count; ++index) {
        const auto& band = program.bands[index];
        if (active(program, index)) {
            coefficients[index] = BiquadCoefficients::design(spec_, band);
            const auto peak = coefficients[index].peak_db();

            if (!peak || !std::isfinite(*peak))
                return false;

            auto& reserved = reserved_gain_db[band.channel.value_or(0)];
            reserved += std::max(0.0, *peak);
            if (reserved > working_gain_db)
                return false;
        }
    }

    for (const auto& band : program.tone_bands()) {
        if (band.gain_db == 0 || band.frequency > spec_.sample_rate * config_.highest_band_share)
            continue;
        const auto peak = BiquadCoefficients::design(spec_, band).peak_db();
        if (!peak || !std::isfinite(*peak))
            return false;
        for (auto& reserved : reserved_gain_db) {
            reserved += std::max(0.0, *peak);
            if (reserved > working_gain_db)
                return false;
        }
    }

    if (preview)
        preview_ = program;
    else {
        settings_.for_stream(spec_) = program;
        preview_.reset();
    }
    prepare(coefficients);
    publish();

    return true;
}

bool EqualizerParameters::band_active(std::size_t index) const noexcept
{
    return active(program(), index);
}

bool EqualizerParameters::active(const EqualizerProgram& program, std::size_t index) const noexcept
{
    if (index >= program.count)
        return false;

    const auto& band = program.bands[index];
    const bool routed = program.independent ? band.channel && *band.channel < spec_.num_channels &&
            spec_.num_channels <= EqualizerProgram::max_channels
                                            : !band.channel;
    return routed && band.enabled &&
        band.frequency <= spec_.sample_rate * config_.highest_band_share;
}

void EqualizerParameters::prepare(std::span<const BiquadCoefficients> coefficients) noexcept
{
    EqualizerPublication::Bank prepared{};
    num_bands_ = 0;

    const auto& rendering = render_program();
    for (std::size_t index = 0; index < rendering.count; ++index) {
        if (!active(rendering, index))
            continue;

        ++num_bands_;
        const auto& band = rendering.bands[index];
        if (band.uses_gain() && band.gain_db == 0.0F)
            continue;

        const auto slot = prepared.num_bands++;
        prepared.identities[slot] = band.id;
        prepared.kinds[slot] = band.kind;
        prepared.channels[slot] = band.channel;
        prepared.coefficients[slot] =
            coefficients.empty() ? BiquadCoefficients::design(spec_, band) : coefficients[index];
    }

    for (const auto& band : rendering.tone_bands()) {
        if (band.gain_db == 0 || band.frequency > spec_.sample_rate * config_.highest_band_share)
            continue;
        const auto slot = prepared.num_bands++;
        prepared.identities[slot] = band.id;
        prepared.kinds[slot] = band.kind;
        prepared.tones[slot] = true;
        prepared.coefficients[slot] = BiquadCoefficients::design(spec_, band);
    }

    float peak_db{0.0F};
    const auto paths = rendering.independent
        ? std::min(spec_.num_channels, EqualizerProgram::max_channels)
        : std::size_t{1};

    for (std::size_t channel = 0; channel < paths; ++channel) {
        std::array<BiquadCoefficients, EqualizerProgram::capacity + ToneSettings::count> path;
        std::size_t count{0};
        for (std::size_t index = 0; index < prepared.num_bands; ++index) {
            if (!prepared.channels[index] || *prepared.channels[index] == channel)
                path[count++] = prepared.coefficients[index];
        }
        peak_db = std::max(peak_db, cascade_peak_db(std::span{path}.first(count)));
    }

    prepared.preserve_volume = settings_.preserve_volume;
    preamp_db_ = prepared.preserve_volume ? 0.0F : -peak_db;
    prepared.preamp = amplitude(preamp_db_);
    compiled_ = prepared;
}

void EqualizerParameters::publish() noexcept
{
    compiled_.enabled = render_program().enabled;
    compiled_.generation = ++generation_;
    publication_.publish(compiled_);
}

const EqualizerPublication::Bank& EqualizerParameters::acquire_for_processing() noexcept
{
    return publication_.acquire();
}

} // namespace wiola::audio
