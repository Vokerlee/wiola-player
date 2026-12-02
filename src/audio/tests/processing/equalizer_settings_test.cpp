/**
 * @file
 * @brief Saved semantic-layout equalizer activation contracts.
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

#include <allocation_failure.hpp>
#include <wiola/audio/equalizer.hpp>
#include <wiola/audio/equalizer_settings.hpp>

#include <gtest/gtest.h>

#include <array>

using namespace wiola;
using namespace wiola::audio;
using namespace wiola::units;

TEST(EqualizerSettings, SelectsDeclaredModesWithoutGuessingAnUnknownSixChannelLayout)
{
    EXPECT_EQ(equalizer_mode({.num_channels = 1}), EqualizerMode::mono);
    EXPECT_EQ(equalizer_mode({}), EqualizerMode::stereo);
    EXPECT_EQ(equalizer_mode({.num_channels = 6,
                  .channel_layout = pcm::ChannelLayout::five_point_one_side}),
        EqualizerMode::surround);
    EXPECT_EQ(equalizer_mode({.num_channels = 6,
                  .channel_layout = pcm::ChannelLayout::five_point_one_back}),
        EqualizerMode::surround);
    EXPECT_EQ(equalizer_mode({.num_channels = 6}), EqualizerMode::other);
}

TEST(EqualizerSettings, StreamActivationRestoresEachModesOwnSavedProgramBeforeRendering)
{
    const auto equalizer = core::Lease<Equalizer>::make(pcm::StreamSpec{});
    auto settings = EqualizerSettings::defaults(equalizer->layout());
    for (std::size_t mode = 0; mode < settings.programs.size(); ++mode)
        settings.programs[mode].bands[0].gain_db = -static_cast<float>(mode + 1);
    ASSERT_TRUE(equalizer->apply_settings(settings));

    const std::array formats{
        pcm::StreamSpec{.num_channels = 1},
        pcm::StreamSpec{},
        pcm::StreamSpec{.num_channels = 6,
                        .channel_layout = pcm::ChannelLayout::five_point_one_side},
        pcm::StreamSpec{.num_channels = 3}
    };
    for (const auto spec : formats) {
        Stage::configure(equalizer, spec);
        EXPECT_EQ(equalizer->program(), settings.for_stream(spec));
        EXPECT_EQ(equalizer->settings(), settings);
    }

    Stage::configure(equalizer, pcm::StreamSpec{});
    equalizer->set_band_gain(0, -6.0F);
    EXPECT_EQ(equalizer->settings().programs[0], settings.programs[0]);
    EXPECT_EQ(equalizer->band_gain(0), -6.0F);
    Stage::configure(equalizer, formats[2]);
    EXPECT_EQ(equalizer->program(), settings.programs[2]);
}

TEST(EqualizerSettings, InvalidModesAreRejectedTogetherAndPreparedStreamsAdoptLatestSettings)
{
    const auto equalizer = core::Lease<Equalizer>::make(pcm::StreamSpec{});
    auto settings = EqualizerSettings::defaults(equalizer->layout());
    ASSERT_TRUE(equalizer->apply_settings(settings));
    const auto prepared = Stage::prepare(equalizer, {.num_channels = 1});
    settings.programs[0].bands[0].gain_db = -4.0F;
    ASSERT_TRUE(equalizer->apply_settings(settings));
    ASSERT_TRUE(prepared->commit());
    EXPECT_EQ(equalizer->band_gain(0), -4.0F);

    const auto accepted = equalizer->settings();
    settings.programs[1].bands[0].gain_db = 100.0F;
    EXPECT_FALSE(equalizer->apply_settings(settings));
    EXPECT_EQ(equalizer->settings(), accepted);
}

TEST(EqualizerSettings, PublishingAndRenderingSavedSettingsAllocatesNothing)
{
    const auto equalizer = core::Lease<Equalizer>::make(pcm::StreamSpec{});
    auto settings = EqualizerSettings::defaults(equalizer->layout());
    settings.programs[1].bands[0].gain_db = -3.0F;
    bool applied{false};
    std::array<float, 1024> samples{};
    {
#if WIOLA_TEST_ALLOCATOR_REPLACEMENT
        const wiola::testing::AllocationFailure failure{0};
#endif
        applied = equalizer->apply_settings(settings);
        equalizer->process(samples);
    }
    EXPECT_TRUE(applied);
    EXPECT_EQ(equalizer->settings(), settings);
}
