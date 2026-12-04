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

#include "equalizer_config.hpp"
#include "tone_settings.hpp"

#include <wiola/media/stream_spec.hpp>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace wiola::audio {

enum class FilterKind {
    bell,
    low_shelf,
    high_shelf,
    high_pass,
    low_pass,
    notch,
};

/// Stable within one channel route, independent of a band's row or frequency.
struct EqualizerBandId {
    std::uint64_t value{0};
    constexpr bool operator==(const EqualizerBandId&) const = default;
};

struct EqualizerBand {
    EqualizerBandId id{};
    FilterKind kind{FilterKind::bell};
    units::Frequency frequency{1000.0};
    float gain_db{0.0F};
    double quality{1.0};
    bool enabled{true};
    /// No target means the linked route; a value identifies one interleaved channel.
    std::optional<std::size_t> channel{};

    [[nodiscard]] bool uses_gain() const noexcept;
    [[nodiscard]] std::array<units::Frequency, 2> width_edges() const noexcept;
    [[nodiscard]] double quality_at(units::Frequency edge) const noexcept;
    [[nodiscard]] std::optional<double> response_db(pcm::StreamSpec spec,
        units::Frequency frequency) const noexcept;
    [[nodiscard]] bool valid(float gain_limit) const noexcept;
    bool operator==(const EqualizerBand&) const = default;
};

/// One bounded, owned control value; applying it never exposes a partially edited preset.
struct EqualizerProgram {
    static constexpr std::size_t capacity{BandLayout::max_count};
    static constexpr std::size_t max_channels{8};
    static constexpr std::size_t storage_capacity{capacity * (max_channels + 1)};
    static constexpr std::size_t compiled_capacity{capacity * max_channels + ToneSettings::count};
    static constexpr double minimum_quality{0.1};
    static constexpr double maximum_quality{20.0};

    std::array<EqualizerBand, storage_capacity> bands{};
    std::size_t count{0};
    bool enabled{true};
    bool independent{false};
    ToneSettings tones{};

    [[nodiscard]] bool valid(float gain_limit) const noexcept;
    [[nodiscard]] std::array<EqualizerBand, ToneSettings::count> tone_bands() const noexcept;
    [[nodiscard]] std::span<const EqualizerBand> view() const noexcept;
    [[nodiscard]] static EqualizerProgram graphic(const BandLayout& layout) noexcept;
    bool operator==(const EqualizerProgram& other) const noexcept;
};

} // namespace wiola::audio
