#include <wiola/audio/loudness_meter.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <vector>

using namespace wiola::units;
using wiola::audio::LoudnessMeter;

namespace {

double tone(wiola::pcm::StreamSpec spec, std::size_t channel)
{
    LoudnessMeter meter{spec};
    const auto rate = static_cast<std::size_t>(spec.sample_rate.hz());
    std::vector<float> samples(100 * spec.num_channels);
    EXPECT_FALSE(meter.short_term());
    for (std::size_t offset = 0; offset < rate * 4; offset += 100) {
        std::ranges::fill(samples, 0);
        for (std::size_t frame = 0; frame < 100; ++frame)
            samples[frame * spec.num_channels + channel] = static_cast<float>(.1 *
                std::sin(2 * std::numbers::pi * 1000 * (offset + frame) / rate));
        meter.process(samples);
    }
    const auto result = meter.short_term();
    meter.reset();
    EXPECT_FALSE(meter.short_term());
    return result.value_or(-1000);
}

TEST(LoudnessMeter, MatchesReferenceKWeightedToneAcrossStreamRates)
{
    // FFmpeg ebur128: 1 kHz sine, amplitude .1, mono => -23.0 LUFS.
    for (auto rate : {44100_Hz, 48_kHz, 96_kHz})
        EXPECT_NEAR(tone({.sample_rate = rate, .num_channels = 1}, 0), -23.0, .05);
}

TEST(LoudnessMeter, UsesDeclaredSpeakersAndExcludesTheSubwoofer)
{
    using wiola::pcm::ChannelLayout;
    const wiola::pcm::StreamSpec surround{.sample_rate = 48_kHz,
        .num_channels = 6,
        .channel_layout = ChannelLayout::five_point_one_side};
    EXPECT_NEAR(tone(surround, 0), -23.0, .05);
    EXPECT_NEAR(tone(surround, 4), -23.0 + 10 * std::log10(1.41), .05);
    EXPECT_EQ(tone(surround, 3), -1000);
    EXPECT_EQ(tone({.sample_rate = 48_kHz, .num_channels = 6}, 0), -1000);
}

TEST(LoudnessMeter, SilenceAndIncompleteFramesNeverBecomeALoudnessReading)
{
    LoudnessMeter meter{
        {.sample_rate = 48_kHz, .num_channels = 2}
    };
    std::array<float, 1001> silence{};
    for (int block = 0; block < 400; ++block)
        meter.process(silence);
    EXPECT_FALSE(meter.short_term());
}

} // namespace

TEST(LoudnessMeter, ReportsUnsupportedFormatsBeforeStartingAnalysis)
{
    EXPECT_TRUE(LoudnessMeter::supports({.sample_rate = 48_kHz, .num_channels = 2}));
    EXPECT_FALSE(LoudnessMeter::supports({.sample_rate = 4_kHz, .num_channels = 2}));
    EXPECT_FALSE(LoudnessMeter::supports({.sample_rate = 48_kHz, .num_channels = 6}));
    EXPECT_FALSE(LoudnessMeter::supports({.sample_rate = 48_kHz, .num_channels = 9}));
}

TEST(LoudnessMeter, InvalidAnalysisFormatsFailBeforeAnySamplesAreAccepted)
{
    using wiola::pcm::StreamSpec;
    for (const auto spec : {StreamSpec{.sample_rate = 0_Hz}, StreamSpec{.sample_rate = 4_kHz},
             StreamSpec{.num_channels = 9}}) {
        EXPECT_FALSE(LoudnessMeter::supports(spec));
        EXPECT_THROW(static_cast<void>(LoudnessMeter{spec}), std::invalid_argument);
    }
}
