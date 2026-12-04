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

#include "biquad.hpp"
#include "equalizer_program.hpp"

#include <algorithm>

namespace wiola::audio {

bool EqualizerBand::uses_gain() const noexcept
{
    return kind == FilterKind::bell || kind == FilterKind::low_shelf ||
        kind == FilterKind::high_shelf;
}

std::array<units::Frequency, 2> EqualizerBand::width_edges() const noexcept
{
    const double center = frequency.hz();
    const double width = center / quality;
    const double low = 2 * center * center / (std::hypot(width, 2 * center) + width);
    return {units::Frequency{low}, units::Frequency{low + width}};
}

double EqualizerBand::quality_at(units::Frequency edge) const noexcept
{
    const double value = edge.hz();
    if (!std::isfinite(value) || value <= 0)
        return quality;
    const double width = std::abs(value - frequency.hz() * frequency.hz() / value);
    return std::clamp(frequency.hz() / width, EqualizerProgram::minimum_quality,
        EqualizerProgram::maximum_quality);
}

std::optional<double> EqualizerBand::response_db(pcm::StreamSpec spec,
    units::Frequency point) const noexcept
{
    return (enabled ? BiquadCoefficients::design(spec, *this) : BiquadCoefficients{})
        .response_db(spec, point);
}

bool EqualizerBand::valid(float gain_limit) const noexcept
{
    switch (kind) {
    case FilterKind::bell:
    case FilterKind::low_shelf:
    case FilterKind::high_shelf:
    case FilterKind::high_pass:
    case FilterKind::low_pass:
    case FilterKind::notch:
        break;
    default:
        return false;
    }

    return id.value != 0 && std::isfinite(frequency.hz()) && frequency.hz() >= 1.0 &&
        std::isfinite(gain_db) && std::abs(gain_db) <= gain_limit && std::isfinite(quality) &&
        quality >= EqualizerProgram::minimum_quality &&
        quality <= EqualizerProgram::maximum_quality &&
        (!channel || *channel < EqualizerProgram::max_channels);
}

bool EqualizerProgram::operator==(const EqualizerProgram& other) const noexcept
{
    return count == other.count && enabled == other.enabled && independent == other.independent &&
        tones == other.tones && std::ranges::equal(view(), other.view());
}

bool EqualizerProgram::valid(float gain_limit) const noexcept
{
    if (!tones.valid(gain_limit) || count > storage_capacity || !std::isfinite(gain_limit) ||
        gain_limit <= 0.0F)
        return false;

    std::array<std::size_t, max_channels + 1> counts{};
    std::array<std::array<std::uint64_t, capacity>, max_channels + 1> identities{};

    for (const auto& band : view()) {
        if (!band.valid(gain_limit))
            return false;

        const auto route = band.channel ? *band.channel + 1 : 0;
        auto& size = counts[route];
        if (size == capacity)
            return false;

        const auto used = std::span{identities[route]}.first(size);
        if (std::ranges::find(used, band.id.value) != used.end())
            return false;

        identities[route][size++] = band.id.value;
    }

    return true;
}

std::array<EqualizerBand, ToneSettings::count> EqualizerProgram::tone_bands() const noexcept
{
    constexpr double quality{0.7071067811865476};
    return {
        {
         {.id = {1},
                .kind = FilterKind::low_shelf,
                .frequency = units::Frequency{150},
                .gain_db = tones.bass,
                .quality = quality},
         {.id = {2},
                .kind = FilterKind::bell,
                .frequency = units::Frequency{350},
                .gain_db = tones.warmth,
                .quality = quality},
         {.id = {3},
                .kind = FilterKind::high_shelf,
                .frequency = units::Frequency{4000},
                .gain_db = tones.brightness,
                .quality = quality},
         }
    };
}

std::span<const EqualizerBand> EqualizerProgram::view() const noexcept
{
    return std::span{bands}.first(std::min(count, storage_capacity));
}

EqualizerProgram EqualizerProgram::graphic(const BandLayout& layout) noexcept
{
    EqualizerProgram result;
    result.count = std::min(layout.count, capacity);

    for (std::size_t index = 0; index < result.count; ++index) {
        result.bands[index] = {.id = {index + 1},
            .frequency = layout.center(index),
            .quality = layout.quality};
    }

    return result;
}

} // namespace wiola::audio
