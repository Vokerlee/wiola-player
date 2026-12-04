#include <allocation_failure.hpp>
#include <wiola/audio/peak_guard.hpp>
#include <wiola/audio/smoothed_gain.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <limits>

using namespace wiola;

TEST(PeakGuard, ProtectsPeaksWithSharedChannelGainAndRecoversIndependentlyOfChunks)
{
    audio::PeakGuard guard;
    guard.configure({.sample_rate = units::Frequency{1000}});
    std::array<double, 4> samples{4, 2, 0.1, 0.05};
    guard.process(samples);
    EXPECT_NEAR(samples[0], 0.999, 1e-12);
    EXPECT_NEAR(samples[1], 0.999 / 2, 1e-12);
    EXPECT_NEAR(samples[2] / samples[3], 2, 1e-12);
    EXPECT_GT(guard.reduction_db(), 11);
    std::array<double, 2000> silence{};
    guard.process(silence);
    EXPECT_LT(guard.reduction_db(), 0.001);
    guard.reset();
    EXPECT_FLOAT_EQ(guard.reduction_db(), 0);
    std::array invalid{std::numeric_limits<double>::infinity(), 0.5};
    guard.process(invalid);
    EXPECT_DOUBLE_EQ(invalid[0], 0);
    EXPECT_DOUBLE_EQ(invalid[1], 0.5);
}

TEST(PeakGuard, RemainsFiniteAndPreservesIncompleteFramesWithoutAllocations)
{
    audio::PeakGuard guard;
    guard.configure({.num_channels = 6});
    std::array<double, 7> samples{1e100, -1e100, 1, 2, 0, 3, 5};
    {
#if WIOLA_TEST_ALLOCATOR_REPLACEMENT
        const wiola::testing::AllocationFailure failure{0};
#endif
        guard.process(samples);
    }
    for (int i = 0; i < 6; ++i)
        EXPECT_LE(std::abs(samples[i]), 1);
    EXPECT_DOUBLE_EQ(samples[6], 5);
}

TEST(SmoothedGain, RampsIdenticallyPerFrameAndResetsBetweenTracks)
{
    const auto gain = core::Lease<audio::SmoothedGain>::make();
    audio::Stage::configure(gain, {.sample_rate = units::Frequency{1000}});
    EXPECT_FALSE(gain->set_gain(2));
    EXPECT_FALSE(gain->set_gain(std::numeric_limits<float>::quiet_NaN()));
    ASSERT_TRUE(gain->set_gain(0));
    std::array<float, 41> samples;
    samples.fill(1);
    {
#if WIOLA_TEST_ALLOCATOR_REPLACEMENT
        const wiola::testing::AllocationFailure failure{0};
#endif
        gain->process(samples);
    }
    EXPECT_NEAR(samples[0], 0.95, 1e-6);
    EXPECT_FLOAT_EQ(samples[0], samples[1]);
    EXPECT_NEAR(samples[38], 0, 1e-6);
    EXPECT_FLOAT_EQ(samples[40], 1);
    audio::Stage::configure(gain, {});
    EXPECT_FLOAT_EQ(gain->gain(), 1);
}

TEST(GainProtection, UnpreparedProcessorsPreserveTheInputUntilAFrameFormatIsKnown)
{
    audio::PeakGuard guard;
    std::array<double, 3> guarded{2, -2, .5};
    const auto original = guarded;

    guard.process(guarded);

    EXPECT_EQ(guarded, original);
    EXPECT_EQ(guard.reduction_db(), 0);

    const auto gain = core::Lease<audio::SmoothedGain>::make();
    ASSERT_TRUE(gain->set_gain(0));
    std::array<float, 3> attenuated{1, -1, .5F};
    const auto initial = attenuated;

    gain->process(attenuated);

    EXPECT_EQ(attenuated, initial);
}
