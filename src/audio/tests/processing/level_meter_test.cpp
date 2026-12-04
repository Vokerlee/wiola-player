#include <allocation_failure.hpp>
#include <wiola/audio/level_meter.hpp>

#include <gtest/gtest.h>

#include <array>
#include <atomic>
#include <cmath>
#include <limits>
#include <thread>

using namespace wiola;

TEST(LevelMeter, MeasuresWholeFramesWithoutChangingAnySamples)
{
    const auto meter = core::Lease<audio::LevelMeter>::make();
    EXPECT_EQ(meter->snapshot().sequence, 0U);
    audio::Stage::configure(meter, {});
    std::array input{0.5F, -0.5F, 2.0F, 0.0F, 9.0F};
    const auto original = input;
    meter->process(input);
    const auto value = meter->snapshot();
    EXPECT_EQ(input, original);
    EXPECT_EQ(value.frames, 2U);
    EXPECT_EQ(value.overloads, 1U);
    EXPECT_DOUBLE_EQ(value.peak, 2);
    EXPECT_NEAR(value.rms, std::sqrt(4.5 / 4), 1e-12);
    EXPECT_NEAR(audio::LevelSnapshot::dbfs(0.5), -6.020599913, 1e-8);
    EXPECT_TRUE(std::isinf(audio::LevelSnapshot::dbfs(0)));
    EXPECT_TRUE(std::isinf(audio::LevelSnapshot::dbfs(std::numeric_limits<double>::quiet_NaN())));
    meter->reset();
    EXPECT_EQ(meter->snapshot().frames, 0U);
    EXPECT_GT(meter->snapshot().epoch, value.epoch);
}

TEST(LevelMeter, HoldsPeaksAndOverloadsAcrossSkippedReadsAndSanitizesOnlyItsStatistics)
{
    const auto meter = core::Lease<audio::LevelMeter>::make();
    audio::Stage::configure(meter, {.sample_rate = units::Frequency{1000}, .num_channels = 1});
    std::array<float, 500> input;
    input.fill(0);
    input[0] = 1.5F;
    input[1] = std::numeric_limits<float>::infinity();
    meter->process(input);
    input.fill(0);
    meter->process(input);
    EXPECT_EQ(meter->snapshot().overloads, 2U);
    EXPECT_DOUBLE_EQ(meter->snapshot().held_peak, 1.5);
    meter->process(input);
    EXPECT_NEAR(meter->snapshot().held_peak, 1.5 * std::pow(10.0, -6.0 / 20), 1e-12);
    audio::Stage::configure(meter, {.num_channels = 6});
    EXPECT_EQ(meter->snapshot().overloads, 0U);
}

TEST(LevelMeter, PublicationIsCoherentDuringRenderingAndAllocatesNothing)
{
    const auto meter = core::Lease<audio::LevelMeter>::make();
    audio::Stage::configure(meter, {});
    std::array<float, 256> samples;
    samples.fill(0.25F);
    {
#if WIOLA_TEST_ALLOCATOR_REPLACEMENT
        const wiola::testing::AllocationFailure failure{0};
#endif
        meter->process(samples);
        static_cast<void>(meter->snapshot());
        meter->reset();
    }
    std::atomic<bool> done{false};
    std::thread render{[&] {
        for (int i = 0; i < 5000; ++i)
            meter->process(samples);
        done.store(true, std::memory_order_release);
    }};
    bool coherent{true};
    while (!done.load(std::memory_order_acquire)) {
        const auto snapshot = meter->snapshot();
        coherent &= snapshot.sequence == 0 || (snapshot.peak == 0.25 && snapshot.rms == 0.25);
    }
    render.join();
    EXPECT_TRUE(coherent);
}

TEST(LevelMeter, EmptyAndIncompleteCallbacksDoNotPublishAFictitiousMeasurement)
{
    const auto meter = core::Lease<audio::LevelMeter>::make();
    std::array<float, 1> partial{.5F};

    meter->process(partial);
    EXPECT_EQ(meter->snapshot().sequence, 0);

    audio::Stage::configure(meter, {.num_channels = 2});
    const auto before = meter->snapshot();
    meter->process({});
    meter->process(partial);
    const auto after = meter->snapshot();

    EXPECT_EQ(after.epoch, before.epoch);
    EXPECT_EQ(after.sequence, before.sequence);
    EXPECT_EQ(after.frames, 0);
    EXPECT_EQ(partial[0], .5F);
}
