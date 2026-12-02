/**
 * @file
 * @brief Speaker identity and unknown-layout contracts.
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

#include <wiola/media/channel_layout.hpp>

#include <gtest/gtest.h>

#include <array>

using namespace wiola::pcm;

TEST(ChannelLayout, MonoAndStereoCountsDescribeUnspecifiedDecoderLayouts)
{
    EXPECT_EQ(channel_role({.num_channels = 1}, 0), ChannelRole::mono);
    EXPECT_EQ(channel_role({}, 0), ChannelRole::front_left);
    EXPECT_EQ(channel_role({}, 1), ChannelRole::front_right);
    EXPECT_EQ(channel_role({}, 2), ChannelRole::unknown);
}

TEST(ChannelLayout, SurroundUsesTheDeclaredCanonicalSpeakerOrder)
{
    const StreamSpec spec{.num_channels = 6, .channel_layout = ChannelLayout::five_point_one_side};
    const std::array expected{ChannelRole::front_left, ChannelRole::front_right,
        ChannelRole::front_center, ChannelRole::low_frequency, ChannelRole::side_left,
        ChannelRole::side_right};

    for (std::size_t channel = 0; channel < expected.size(); ++channel)
        EXPECT_EQ(channel_role(spec, channel), expected[channel]);

    EXPECT_EQ(channel_role(spec, 6), ChannelRole::unknown);
}

TEST(ChannelLayout, UnknownOrInconsistentMetadataNeverInventsSpeakerPositions)
{
    EXPECT_EQ(channel_role({.num_channels = 6}, 0), ChannelRole::unknown);
    EXPECT_EQ(channel_role({.num_channels = 2, .channel_layout = ChannelLayout::mono}, 0),
        ChannelRole::unknown);
    EXPECT_EQ(channel_role({.num_channels = 1, .channel_layout = ChannelLayout::stereo}, 0),
        ChannelRole::unknown);
    EXPECT_EQ(
        channel_role({.num_channels = 2, .channel_layout = ChannelLayout::five_point_one_side}, 0),
        ChannelRole::unknown
    );
    EXPECT_EQ(channel_role({.num_channels = 0}, 0), ChannelRole::unknown);
}

TEST(ChannelLayout, RearSurroundPreservesItsDistinctSpeakerNames)
{
    const StreamSpec spec{.num_channels = 6, .channel_layout = ChannelLayout::five_point_one_back};
    EXPECT_EQ(channel_role(spec, 0), ChannelRole::front_left);
    EXPECT_EQ(channel_role(spec, 3), ChannelRole::low_frequency);
    EXPECT_EQ(channel_role(spec, 4), ChannelRole::back_left);
    EXPECT_EQ(channel_role(spec, 5), ChannelRole::back_right);
    EXPECT_EQ(channel_role(spec, 6), ChannelRole::unknown);
}
