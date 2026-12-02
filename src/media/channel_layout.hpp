/**
 * @file
 * @brief Portable speaker identities for an interleaved PCM stream.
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

#include "stream_spec.hpp"

#include <array>
#include <cstddef>

namespace wiola::pcm {

enum class ChannelRole {
    unknown,
    mono,
    front_left,
    front_right,
    front_center,
    low_frequency,
    side_left,
    side_right,
    back_left,
    back_right,
};

/// Describes decoded PCM, independently of the output device's eventual downmix.
/// Unknown multichannel layouts deliberately retain numbered channels.
[[nodiscard]] constexpr ChannelRole channel_role(StreamSpec spec, std::size_t channel) noexcept
{
    if (channel >= spec.num_channels)
        return ChannelRole::unknown;

    if ((spec.channel_layout == ChannelLayout::unspecified ||
            spec.channel_layout == ChannelLayout::mono) &&
        spec.num_channels == 1)
        return ChannelRole::mono;

    if ((spec.channel_layout == ChannelLayout::unspecified ||
            spec.channel_layout == ChannelLayout::stereo) &&
        spec.num_channels == 2)
        return channel == 0 ? ChannelRole::front_left : ChannelRole::front_right;

    constexpr std::array surround{ChannelRole::front_left, ChannelRole::front_right,
        ChannelRole::front_center, ChannelRole::low_frequency, ChannelRole::side_left,
        ChannelRole::side_right};

    if (spec.channel_layout == ChannelLayout::five_point_one_side &&
        spec.num_channels == surround.size())
        return surround[channel];

    constexpr std::array rear{ChannelRole::front_left, ChannelRole::front_right,
        ChannelRole::front_center, ChannelRole::low_frequency, ChannelRole::back_left,
        ChannelRole::back_right};
    if (spec.channel_layout == ChannelLayout::five_point_one_back &&
        spec.num_channels == rear.size())
        return rear[channel];

    return ChannelRole::unknown;
}

} // namespace wiola::pcm
