/**
 * @file
 * @brief Saved equalizer programs selected by decoded channel layout.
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

#include "equalizer_program.hpp"

#include <wiola/media/channel_layout.hpp>

#include <algorithm>
#include <array>
#include <cstddef>

namespace wiola::audio {

enum class EqualizerMode {
    mono,
    stereo,
    surround,
    other,
    count,
};

[[nodiscard]] constexpr EqualizerMode equalizer_mode(pcm::StreamSpec spec) noexcept
{
    const auto first = pcm::channel_role(spec, 0);
    if (first == pcm::ChannelRole::mono)
        return EqualizerMode::mono;
    if (spec.num_channels == 2 && first == pcm::ChannelRole::front_left)
        return EqualizerMode::stereo;
    if ((spec.channel_layout == pcm::ChannelLayout::five_point_one_side ||
            spec.channel_layout == pcm::ChannelLayout::five_point_one_back) &&
        spec.num_channels == 6)
        return EqualizerMode::surround;
    return EqualizerMode::other;
}

/// Separate saved linked/independent programs for each semantic track mode. Fixed owned storage
/// permits stopped stream activation to copy the latest settings without allocating or throwing.
struct EqualizerSettings {
    static constexpr std::size_t mode_count{static_cast<std::size_t>(EqualizerMode::count)};
    std::array<EqualizerProgram, mode_count> programs{};
    /// False preserves the legacy single-program API until layout settings are supplied.
    bool per_layout{true};
    bool preserve_volume{false};

    [[nodiscard]] EqualizerProgram& for_stream(pcm::StreamSpec spec) noexcept
    {
        return programs[per_layout ? static_cast<std::size_t>(equalizer_mode(spec)) : 0];
    }

    [[nodiscard]] const EqualizerProgram& for_stream(pcm::StreamSpec spec) const noexcept
    {
        return programs[per_layout ? static_cast<std::size_t>(equalizer_mode(spec)) : 0];
    }

    [[nodiscard]] bool valid(float gain_limit) const noexcept
    {
        return std::ranges::all_of(programs,
            [gain_limit](const auto& program) { return program.valid(gain_limit); });
    }

    [[nodiscard]] static EqualizerSettings defaults(const BandLayout& layout) noexcept
    {
        EqualizerSettings result;
        for (auto& program : result.programs)
            program = EqualizerProgram::graphic(layout);
        return result;
    }

    bool operator==(const EqualizerSettings&) const = default;
};

} // namespace wiola::audio
