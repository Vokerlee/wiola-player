#include <allocation_failure.hpp>
#include <fakes/tone.hpp>
#include <wiola/audio/equalizer.hpp>
#include <wiola/audio/equalizer_audition.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <limits>
#include <vector>

namespace {

using namespace wiola;
using namespace wiola::audio;
using namespace wiola::units;

EqualizerBand band()
{
    return {.id = {7}, .frequency = Frequency{1000}, .quality = 1};
}

TEST(EqualizerAudition, DerivesABoundedUnityGainWindowFromCenterAndQuality)
{
    const auto window = make_band_audition(band(), {}, {});
    ASSERT_TRUE(window);
    EXPECT_TRUE(window->valid(12));
    EXPECT_EQ(window->count, 2U);
    EXPECT_EQ(window->bands[0].kind, FilterKind::high_pass);
    EXPECT_EQ(window->bands[1].kind, FilterKind::low_pass);
    const double lower = window->bands[0].frequency.hz();
    const double upper = window->bands[1].frequency.hz();
    EXPECT_NEAR(upper - lower, 1000, 1e-8);
    EXPECT_NEAR(lower * upper, 1000 * 1000, 1e-6);
    auto disabled = band();
    disabled.enabled = false;
    EXPECT_FALSE(make_band_audition(disabled, {}, {}));
    disabled = band();
    disabled.quality = std::numeric_limits<double>::quiet_NaN();
    EXPECT_FALSE(make_band_audition(disabled, {}, {}));
    disabled = band();
    disabled.frequency = Frequency{100000};
    EXPECT_FALSE(make_band_audition(disabled, {}, {}));
    disabled.frequency = Frequency{0.1};
    EXPECT_FALSE(make_band_audition(disabled, {}, {}));
    EXPECT_FALSE(make_band_audition(band(), {.num_channels = 0}, {}));
    EXPECT_FALSE(make_band_audition(band(), {}, {.highest_band_share = 0.6}));
    disabled = band();
    disabled.frequency = Frequency{1};
    EXPECT_FALSE(make_band_audition(disabled, {.sample_rate = Frequency{2.5}}, {}));
}

TEST(EqualizerAudition, PreviewChangesOnlyRenderingAndPassesTheSelectedFrequencyRegion)
{
    const auto equalizer = core::Lease<Equalizer>::make(pcm::StreamSpec{});
    auto settings = EqualizerSettings::defaults(equalizer->layout());
    settings.programs[1].bands[0].gain_db = 3;
    ASSERT_TRUE(equalizer->apply_settings(settings));
    const auto window = make_band_audition(band(), equalizer->stream_spec(), equalizer->config());
    ASSERT_TRUE(window);
    ASSERT_TRUE(equalizer->preview_program(*window));
    EXPECT_TRUE(equalizer->previewing());
    EXPECT_EQ(equalizer->settings(), settings);
    EXPECT_EQ(equalizer->program(), settings.programs[1]);
    const auto center = equalizer->response_db(Frequency{1000});
    ASSERT_TRUE(center);
    EXPECT_GT(*center, -4);
    EXPECT_LT(*center, 0.001);
    EXPECT_LT(*equalizer->response_db(Frequency{100}), *center - 25);
    EXPECT_LT(*equalizer->response_db(Frequency{10000}), *center - 25);
    auto invalid = *window;
    invalid.bands[0].quality = -1;
    EXPECT_FALSE(equalizer->preview_program(invalid));
    EXPECT_TRUE(equalizer->previewing());
    EXPECT_EQ(equalizer->response_db(Frequency{1000}), center);
    equalizer->cancel_preview();
    EXPECT_FALSE(equalizer->previewing());
    EXPECT_EQ(equalizer->settings(), settings);
}

TEST(EqualizerAudition, EndingPreviewNeverRestoresAnOldEditOrBypassState)
{
    const auto equalizer = core::Lease<Equalizer>::make(pcm::StreamSpec{});
    const auto window = *make_band_audition(band(), {}, equalizer->config());
    ASSERT_TRUE(equalizer->preview_program(window));
    equalizer->set_band_gain(0, -6);
    EXPECT_FALSE(equalizer->previewing());
    equalizer->cancel_preview();
    EXPECT_FLOAT_EQ(equalizer->band_gain(0), -6);
    ASSERT_TRUE(equalizer->preview_program(window));
    equalizer->set_band_gain(0, -6);
    EXPECT_FALSE(equalizer->previewing());
    ASSERT_TRUE(equalizer->preview_program(window));
    equalizer->set_enabled(false);
    EXPECT_FALSE(equalizer->previewing());
    EXPECT_FALSE(equalizer->enabled());
    EXPECT_DOUBLE_EQ(*equalizer->response_db(Frequency{100}), 0);
    ASSERT_TRUE(equalizer->preview_program(window));
    EXPECT_LT(*equalizer->response_db(Frequency{100}), -25);
    equalizer->set_enabled(false);
    EXPECT_FALSE(equalizer->previewing());
    EXPECT_FALSE(equalizer->enabled());
    ASSERT_TRUE(equalizer->preview_program(window));
    auto settings = EqualizerSettings::defaults(equalizer->layout());
    settings.programs[1].bands[0].gain_db = 2;
    ASSERT_TRUE(equalizer->apply_settings(settings));
    EXPECT_FALSE(equalizer->previewing());
    EXPECT_EQ(equalizer->settings(), settings);
}

TEST(EqualizerAudition, StreamReplacementAdoptsAuthoredSettingsAndDropsTemporaryListening)
{
    const auto equalizer = core::Lease<Equalizer>::make(pcm::StreamSpec{});
    auto settings = EqualizerSettings::defaults(equalizer->layout());
    settings.programs[0].bands[0].gain_db = -3;
    ASSERT_TRUE(equalizer->apply_settings(settings));
    const auto prepared = Stage::prepare(equalizer, {.num_channels = 1});
    ASSERT_TRUE(equalizer->preview_program(*make_band_audition(band(), {}, equalizer->config())));
    ASSERT_TRUE(prepared->commit());
    EXPECT_FALSE(equalizer->previewing());
    EXPECT_EQ(equalizer->program(), settings.programs[0]);
    EXPECT_EQ(equalizer->settings(), settings);
}

TEST(EqualizerAudition, RenderingAndCancellingAreAllocationFreeAndKeepAudioFinite)
{
    for (const auto channels : {1U, 2U, 6U}) {
        const pcm::StreamSpec spec{.num_channels = channels};
        const auto equalizer = core::Lease<Equalizer>::make(spec);
        const auto authored = equalizer->program();
        const auto window = *make_band_audition(band(), spec, equalizer->config());
        std::array<float, 1536> samples;
        samples.fill(0.25F);
        bool accepted{};
        {
#if WIOLA_TEST_ALLOCATOR_REPLACEMENT
            const wiola::testing::AllocationFailure failure{0};
#endif
            accepted = equalizer->preview_program(window);
            equalizer->process(samples);
            equalizer->cancel_preview();
            equalizer->process(samples);
        }
        EXPECT_TRUE(accepted);
        EXPECT_FALSE(equalizer->previewing());
        EXPECT_EQ(equalizer->program(), authored);
        for (const auto sample : samples)
            EXPECT_TRUE(std::isfinite(sample));
    }
}

} // namespace

TEST(EqualizerAudition, RenderedToneLevelsMatchThePreviewResponseInEveryChannelShape)
{
    for (const auto channels : {1U, 2U, 6U}) {
        for (const double frequency : {100.0, 1000.0, 10000.0}) {
            const pcm::StreamSpec spec{.num_channels = channels};
            const auto eq = core::Lease<Equalizer>::make(spec);
            ASSERT_TRUE(eq->preview_program(*make_band_audition(band(), spec, eq->config())));
            wiola::testing::SineSource source{spec, Frequency{frequency}, 0.5F};
            std::vector<float> samples(spec.samples_per(pcm::Frames{512}));
            double reference{}, processed{};
            for (int block = 0; block < 24; ++block) {
                source.render(samples);
                double input{};
                for (const auto sample : samples)
                    input += static_cast<double>(sample) * sample;
                eq->process(samples);
                if (block < 8)
                    continue;
                reference += input;
                for (const auto sample : samples)
                    processed += static_cast<double>(sample) * sample;
            }
            ASSERT_GT(processed, 0);
            EXPECT_NEAR(10 * std::log10(processed / reference),
                *eq->response_db(Frequency{frequency}), 0.08);
        }
    }
}
