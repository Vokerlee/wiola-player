#include <allocation_failure.hpp>
#include <wiola/audio/sound_tools.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <limits>
#include <numbers>
#include <thread>
#include <vector>

using namespace wiola;

namespace {

std::vector<float> signal(double frequency, float amplitude = .5F, std::size_t channels = 2,
    double rate = 48000)
{
    std::vector<float> samples(static_cast<std::size_t>(rate / 2) * channels);
    for (std::size_t frame = 0; frame < samples.size() / channels; ++frame) {
        const auto value = static_cast<float>(amplitude *
            std::sin(2 * std::numbers::pi * frequency * frame / rate));
        for (std::size_t channel = 0; channel < channels; ++channel)
            samples[frame * channels + channel] = value / static_cast<float>(channel + 1);
    }
    return samples;
}

double rms(const std::vector<float>& samples)
{
    double energy{0};
    const auto first = samples.size() / 2;
    for (std::size_t i = first; i < samples.size(); ++i)
        energy += static_cast<double>(samples[i]) * samples[i];
    return std::sqrt(energy / (samples.size() - first));
}

core::Lease<audio::SoundTools> prepared(pcm::StreamSpec spec = {})
{
    auto tools = core::Lease<audio::SoundTools>::make();
    audio::Stage::configure(tools, spec);
    return tools;
}

} // namespace

TEST(SoundTools, DefaultsAndUnpreparedProcessingPreservePcmExactly)
{
    auto tools = core::Lease<audio::SoundTools>::make();
    auto samples = signal(1000);
    const auto original = samples;
    tools->process(samples);
    EXPECT_EQ(samples, original);

    audio::Stage::configure(tools, {});
    tools->process(samples);
    EXPECT_EQ(samples, original);
    EXPECT_EQ(tools->readings().deessing_db, 0);
    EXPECT_EQ(tools->readings().compression_db, 0);
}

TEST(SoundTools, InvalidSettingsAndFailedPreparationsPreserveTheAcceptedState)
{
    auto tools = prepared();
    auto setting = tools->settings();
    setting.deesser.enabled = true;
    ASSERT_TRUE(tools->apply(setting));

    for (float invalid : {-0.1F, 1.1F, std::numeric_limits<float>::quiet_NaN(),
             std::numeric_limits<float>::infinity()}) {
        auto rejected = setting;
        rejected.deesser.amount = invalid;
        EXPECT_FALSE(tools->apply(rejected));
        rejected = setting;
        rejected.compression.amount = invalid;
        EXPECT_FALSE(tools->apply(rejected));
    }
    for (double invalid : {0., 1999., 12001., std::numeric_limits<double>::quiet_NaN()}) {
        auto rejected = setting;
        rejected.deesser.frequency = units::Frequency{invalid};
        EXPECT_FALSE(tools->apply(rejected));
    }
    for (double invalid : {0., 19., 161., std::numeric_limits<double>::infinity()}) {
        auto rejected = setting;
        rejected.rumble.frequency = units::Frequency{invalid};
        EXPECT_FALSE(tools->apply(rejected));
    }
    EXPECT_EQ(tools->settings(), setting);
    EXPECT_THROW(audio::Stage::configure(tools, {.num_channels = 0}), std::invalid_argument);

#if WIOLA_TEST_ALLOCATOR_REPLACEMENT
    {
        const wiola::testing::AllocationFailure fail{0};
        EXPECT_THROW(static_cast<void>(audio::Stage::prepare(tools, {.num_channels = 6})),
            std::bad_alloc);
    }
#endif
    auto samples = signal(9000);
    const auto before = rms(samples);
    tools->process(samples);
    EXPECT_LT(rms(samples), before);
}

TEST(SoundTools, DeEsserAttenuatesLoudSibilanceAndPreservesQuietAndLowFrequencyAudio)
{
    for (const auto frequency : {100., 9000.}) {
        auto tools = prepared();
        auto setting = tools->settings();
        setting.deesser = {.enabled = true, .amount = 1};
        ASSERT_TRUE(tools->apply(setting));
        auto samples = signal(frequency);
        const auto before = rms(samples);
        tools->process(samples);
        const auto ratio = rms(samples) / before;
        if (frequency < 1000)
            EXPECT_NEAR(ratio, 1, .01);
        else {
            EXPECT_LT(ratio, .7);
            EXPECT_GT(tools->readings().deessing_db, 6);
        }
        for (std::size_t i = 0; i < samples.size(); i += 2)
            EXPECT_FLOAT_EQ(samples[i], samples[i + 1] * 2);
    }

    auto tools = prepared();
    audio::SoundToolsSettings setting;
    setting.deesser.enabled = true;
    ASSERT_TRUE(tools->apply(setting));
    auto quiet = signal(9000, .001F);
    const auto before = quiet;
    tools->process(quiet);
    EXPECT_EQ(quiet, before);
}

TEST(SoundTools, RumbleCutRejectsSubBassWithoutDullingTheMidrange)
{
    for (double frequency : {10., 1000.}) {
        auto tools = prepared();
        audio::SoundToolsSettings setting;
        setting.rumble.enabled = true;
        ASSERT_TRUE(tools->apply(setting));
        auto samples = signal(frequency);
        const auto before = rms(samples);
        tools->process(samples);
        if (frequency < 40)
            EXPECT_LT(rms(samples) / before, .3);
        else
            EXPECT_NEAR(rms(samples) / before, 1, .01);
    }
}

TEST(SoundTools, CompressionTamesPeaksWithoutMakeupGainAndSilenceRecovers)
{
    auto tools = prepared();
    audio::SoundToolsSettings setting;
    setting.compression = {.enabled = true, .amount = 1};
    ASSERT_TRUE(tools->apply(setting));
    auto loud = signal(1000, .8F);
    const auto before = rms(loud);
    tools->process(loud);
    EXPECT_LT(rms(loud), before * .8);
    EXPECT_LE(tools->readings().compression_db, 6);

    std::vector<float> silence(48000 * 2);
    tools->process(silence);
    auto quiet = signal(1000, .001F);
    const auto unchanged = quiet;
    tools->process(quiet);
    EXPECT_EQ(quiet, unchanged);
}

TEST(SoundTools, AllChannelShapesKeepChunkBoundariesAndIncompleteFramesIndependent)
{
    for (std::size_t channels : {1U, 2U, 6U, 8U}) {
        auto whole = prepared({.num_channels = channels});
        auto chunks = prepared({.num_channels = channels});
        audio::SoundToolsSettings setting;
        setting.deesser.enabled = setting.compression.enabled = setting.rumble.enabled = true;
        ASSERT_TRUE(whole->apply(setting));
        ASSERT_TRUE(chunks->apply(setting));
        auto expected = signal(7000, .8F, channels);
        auto actual = expected;
        whole->process(expected);

        for (std::size_t offset = 0; offset < actual.size();) {
            const auto count = std::min(channels * 7, actual.size() - offset);
            chunks->process(std::span{actual}.subspan(offset, count));
            offset += count;
        }
        EXPECT_EQ(actual, expected);
        if (channels > 1) {
            std::array<float, 1> partial{.8F};
            chunks->process(partial);
            EXPECT_FLOAT_EQ(partial[0], .8F);
        }
    }
}

TEST(SoundTools, LowSampleRatesBypassUnavailableFrequenciesAndResetForTheNextStream)
{
    auto tools = prepared({.sample_rate = units::Frequency{8000}, .num_channels = 1});
    audio::SoundToolsSettings setting;
    setting.deesser.enabled = true;
    ASSERT_TRUE(tools->apply(setting));
    auto samples = signal(3000, .8F, 1, 8000);
    const auto original = samples;
    tools->process(samples);
    EXPECT_EQ(samples, original);
    EXPECT_FALSE(tools->readings().deesser_available);
    EXPECT_EQ(tools->settings(), setting);

    audio::Stage::configure(tools, {});
    samples = signal(9000);
    tools->process(samples);
    EXPECT_TRUE(tools->readings().deesser_available);
    EXPECT_GT(tools->readings().deessing_db, 0);
    tools->reset();
    EXPECT_EQ(tools->readings().deessing_db, 0);
}

TEST(SoundTools, RenderingAndResetAllocateNothingAndSanitizeInvalidActiveSamples)
{
    auto tools = prepared({.num_channels = 6});
    audio::SoundToolsSettings setting;
    setting.deesser.enabled = setting.compression.enabled = setting.rumble.enabled = true;
    ASSERT_TRUE(tools->apply(setting));
    std::array<float, 12> samples{std::numeric_limits<float>::quiet_NaN(),
        std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity(),
        std::numeric_limits<float>::max(), -std::numeric_limits<float>::max(), 0};
    {
#if WIOLA_TEST_ALLOCATOR_REPLACEMENT
        const wiola::testing::AllocationFailure failure{0};
#endif
        tools->process(samples);
        tools->reset();
        tools->process(samples);
    }
    EXPECT_TRUE(std::ranges::all_of(samples, [](float x) { return std::isfinite(x); }));
}

TEST(SoundTools, MasterBypassFadesToAnExactIdentityAndRetainsAuthoredSettings)
{
    auto tools = prepared();
    audio::SoundToolsSettings setting;
    setting.rumble.enabled = setting.compression.enabled = setting.deesser.enabled = true;
    ASSERT_TRUE(tools->apply(setting));
    auto samples = signal(9000);
    tools->process(samples);

    setting.enabled = false;
    ASSERT_TRUE(tools->apply(setting));
    auto settling = signal(9000);
    tools->process(settling);
    auto dry = signal(9000);
    const auto original = dry;
    tools->process(dry);
    EXPECT_EQ(dry, original);
    EXPECT_EQ(tools->settings(), setting);
    EXPECT_EQ(tools->readings().compression_db, 0);

    audio::Stage::configure(tools, {.sample_rate = units::Frequency{32}});
    std::array<float, 2> low_rate{.1F, .2F};
    tools->process(low_rate);
    EXPECT_FALSE(tools->readings().rumble_available);
}

TEST(SoundTools, SettingsAndReadingsPublishWithoutSharingMutableRenderState)
{
    auto tools = prepared();
    std::atomic<bool> complete{false};
    std::thread render{[&] {
        std::array<float, 256> samples{};
        while (!complete.load(std::memory_order_relaxed)) {
            samples.fill(.5F);
            tools->process(samples);
        }
    }};
    for (int i = 0; i < 1000; ++i) {
        audio::SoundToolsSettings setting;
        setting.deesser.enabled = i % 2;
        setting.compression.enabled = !(i % 2);
        EXPECT_TRUE(tools->apply(setting));
        EXPECT_GE(tools->readings().deessing_db, 0);
    }
    complete.store(true, std::memory_order_relaxed);
    render.join();
}
