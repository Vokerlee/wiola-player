/**
 * @file
 * @brief Tests for lift and cut, one band at a time.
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
#include <fakes/tone.hpp>
#include <wiola/audio/equalizer.hpp>
#include <wiola/media/stream_spec.hpp>
#include <wiola/units.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <limits>
#include <new>
#include <stdexcept>
#include <thread>
#include <vector>

namespace {

using wiola::audio::BandLayout;
using wiola::audio::Equalizer;
using wiola::audio::EqualizerConfig;
using wiola::pcm::Frames;
using wiola::pcm::StreamSpec;
using namespace wiola::units;

constexpr StreamSpec stereo{.sample_rate = 48_kHz, .num_channels = 2};

auto samples()
{
    return std::array{1.0F, -0.5F, 0.25F, 0.0F};
}

/// Level `equalizer` leaves a sine at `tone` with, in decibels against the sine's own level.
double response_db(const wiola::core::Lease<Equalizer>& equalizer, StreamSpec spec, Frequency tone)
{
    constexpr std::size_t num_blocks{40};
    constexpr std::size_t num_frames{512};

    wiola::testing::SineSource source{spec, tone, 0.5F};
    std::vector<float> block(spec.samples_per(Frames{num_frames}));

    double energy{0.0};
    double reference{0.0};

    for (std::size_t i = 0; i < num_blocks; ++i) {
        source.render(block);

        double plain{0.0};

        for (const float sample : block)
            plain += static_cast<double>(sample) * sample;

        equalizer->process(block);

        double shaped{0.0};

        for (const float sample : block)
            shaped += static_cast<double>(sample) * sample;

        // The first blocks are the filters filling up, and say nothing about the response.
        if (i >= num_blocks / 2) {
            reference += plain;
            energy += shaped;
        }
    }

    return 10.0 * std::log10(energy / reference);
}

/// Works the settings out where the samples are shaped, which is where the preamp is decided.
void run_once(const wiola::core::Lease<Equalizer>& equalizer)
{
    std::array<float, 2> block{};

    equalizer->process(block);
}

TEST(EqualizerConfig, RejectsInvalidLayouts)
{
    std::vector<BandLayout> layouts(8);
    layouts[0].count = 0;
    layouts[1].count = BandLayout::max_count + 1;
    layouts[2].first = Frequency{};
    layouts[3].first = Frequency{std::numeric_limits<double>::quiet_NaN()};
    layouts[4].ratio = 1.0;
    layouts[5].ratio = std::numeric_limits<double>::quiet_NaN();
    layouts[6].quality = 0.0;
    layouts[7].quality = std::numeric_limits<double>::quiet_NaN();

    for (const BandLayout& layout : layouts) {
        EXPECT_FALSE(layout.valid());
        EXPECT_THROW(Equalizer(stereo, layout), std::invalid_argument);
    }
}

TEST(EqualizerConfig, RejectsUnsafeProcessingBounds)
{
    std::array<EqualizerConfig, 5> configs{};
    configs[0].highest_band_share = 0.0;
    configs[1].highest_band_share = 0.5;
    configs[2].max_band_gain_db = std::numeric_limits<float>::quiet_NaN();
    configs[3].max_band_gain_db = 0.0F;
    configs[4].highest_band_share = std::numeric_limits<double>::quiet_NaN();

    for (const EqualizerConfig& config : configs) {
        EXPECT_FALSE(config.valid());
        EXPECT_THROW(Equalizer(stereo, config), std::invalid_argument);
    }
}

TEST(EqualizerConfig, OwnsTheGainLimitItExposes)
{
    EqualizerConfig config;
    config.max_band_gain_db = 6.0F;

    const auto equalizer = wiola::core::Lease<Equalizer>::make(stereo, config);

    equalizer->set_band_gain(2, 12.0F);

    EXPECT_FLOAT_EQ(equalizer->band_gain(2), 6.0F);
}

} // namespace

TEST(Equalizer, LaysOutOneBandPerOctave)
{
    const auto equalizer = wiola::core::Lease<Equalizer>::make(stereo);

    ASSERT_EQ(equalizer->num_bands(), 10u);
    EXPECT_EQ(equalizer->band_center(0), 31.25_Hz);
    EXPECT_EQ(equalizer->band_center(9), 16_kHz);

    for (std::size_t i = 1; i < equalizer->num_bands(); ++i)
        EXPECT_DOUBLE_EQ(equalizer->band_center(i) / equalizer->band_center(i - 1), 2.0);
}

/// A band that close to half the sample rate cannot be given its width, so it is not offered.
TEST(Equalizer, DropsBandsTheFormatCannotCarry)
{
    const auto equalizer =
        wiola::core::Lease<Equalizer>::make(StreamSpec{.sample_rate = 22050_Hz, .num_channels = 2});

    EXPECT_EQ(equalizer->num_bands(), 9u);
    EXPECT_EQ(equalizer->band_center(8), 8_kHz);
}

TEST(Equalizer, LeavesEveryBandWellBelowNyquist)
{
    for (const Frequency rate : {8_kHz, 22050_Hz, 44100_Hz, 48_kHz, 96_kHz}) {
        const auto equalizer =
            wiola::core::Lease<Equalizer>::make(StreamSpec{.sample_rate = rate, .num_channels = 2});

        for (std::size_t i = 0; i < equalizer->num_bands(); ++i)
            EXPECT_LT(equalizer->band_center(i), rate / 2.0) << "at " << rate.to<Hz>() << " Hz";
    }
}

TEST(Equalizer, OffersNoBandsForAFormatItCannotUse)
{
    const auto equalizer = wiola::core::Lease<Equalizer>::make(
        StreamSpec{.sample_rate = Frequency{}, .num_channels = 2}
    );

    EXPECT_EQ(equalizer->num_bands(), 0u);
}

/// The row of octave bands is a default, not the only layout it can be built with.
TEST(Equalizer, TakesTheLayoutItIsGiven)
{
    const BandLayout thirds{.first = 20_Hz, .count = 31, .ratio = 1.2599210498948732};
    const auto equalizer = wiola::core::Lease<Equalizer>::make(stereo, thirds);

    EXPECT_EQ(equalizer->band_center(0), 20_Hz);
    EXPECT_NEAR(equalizer->band_center(3).to<Hz>(), 40.0, 1e-9);

    // Three of these to an octave, so the last of the 31 is ten octaves up, which is more than
    // 48 kHz can carry: the cap answers the same way whatever the layout asks for.
    EXPECT_NEAR(equalizer->band_center(30).to<Hz>(), 20480.0, 1e-6);
    EXPECT_EQ(equalizer->num_bands(), 30u);
}

TEST(Equalizer, StartsFlatAndOn)
{
    const auto equalizer = wiola::core::Lease<Equalizer>::make(stereo);

    EXPECT_TRUE(equalizer->enabled());
    EXPECT_FLOAT_EQ(equalizer->preamp(), 0.0F);

    for (std::size_t i = 0; i < equalizer->num_bands(); ++i)
        EXPECT_FLOAT_EQ(equalizer->band_gain(i), 0.0F) << "band " << i;
}

TEST(EqualizerResponse, FlatAndBypassedSettingsHaveUnityResponse)
{
    const auto equalizer = wiola::core::Lease<Equalizer>::make(stereo);

    for (const Frequency tone : {0_Hz, 1_kHz, 24_kHz}) {
        ASSERT_TRUE(equalizer->response_db(tone));
        EXPECT_DOUBLE_EQ(*equalizer->response_db(tone), 0.0);
    }

    equalizer->set_band_gain(5, 12.0F);
    equalizer->set_enabled(false);

    EXPECT_DOUBLE_EQ(*equalizer->response_db(1_kHz), 0.0);
    EXPECT_FALSE(equalizer->response_db(25_kHz));
}

TEST(EqualizerResponse, RejectsAnUnusableRateAndUndefinedSections)
{
    const auto no_rate = wiola::core::Lease<Equalizer>::make(StreamSpec{.sample_rate = Frequency{},
        .num_channels = 2});

    EXPECT_FALSE(no_rate->response_db(0_Hz));

    EqualizerConfig config;
    config.max_band_gain_db = std::numeric_limits<float>::max();
    const auto extreme = wiola::core::Lease<Equalizer>::make(stereo, config);

    const auto accepted = extreme->program();

    extreme->set_band_gain(5, config.max_band_gain_db);

    EXPECT_EQ(extreme->program(), accepted);
    EXPECT_EQ(extreme->response_db(1_kHz), 0.0);
}

TEST(EqualizerResponse, FlatSectionsRemainIdentityAtRemovableEndpointSingularities)
{
    const BandLayout layout{.first = Frequency{1e-20}, .count = 1};
    const auto equalizer = wiola::core::Lease<Equalizer>::make(stereo, layout);

    const auto response = equalizer->response_db(0_Hz);

    ASSERT_TRUE(response);
    EXPECT_DOUBLE_EQ(*response, 0.0);
}

TEST(EqualizerResponse, PredictsTheRenderedCascadeIncludingItsPreamp)
{
    for (const Frequency rate : {8_kHz, 44100_Hz, 48_kHz, 96_kHz}) {
        const StreamSpec spec{.sample_rate = rate, .num_channels = 2};
        const auto equalizer = wiola::core::Lease<Equalizer>::make(spec);

        equalizer->set_band_gain(3, -4.0F);
        equalizer->set_band_gain(5, 6.0F);
        equalizer->set_band_gain(6, 9.0F);

        for (const Frequency tone : {125_Hz, 500_Hz, 1_kHz, 1500_Hz, 3_kHz}) {
            const auto predicted = equalizer->response_db(tone);

            ASSERT_TRUE(predicted);
            EXPECT_NEAR(*predicted, response_db(equalizer, spec, tone), 0.1)
                << "rate=" << rate.hz() << " tone=" << tone.hz();
        }
    }
}

TEST(EqualizerResponse, TracksCommittedStreamChangesAndExcludesInactiveBands)
{
    const auto equalizer = wiola::core::Lease<Equalizer>::make(stereo);

    equalizer->set_band_gain(9, 12.0F);

    const auto high_rate_response = equalizer->response_db(8_kHz);
    ASSERT_TRUE(high_rate_response);
    EXPECT_LT(*high_rate_response, -1.0);

    const auto prepared = wiola::audio::Stage::prepare(equalizer,
        StreamSpec{.sample_rate = 8_kHz, .num_channels = 1});

    EXPECT_EQ(equalizer->response_db(8_kHz), high_rate_response);
    ASSERT_TRUE(prepared->commit());
    EXPECT_FALSE(equalizer->response_db(8_kHz));
    EXPECT_DOUBLE_EQ(*equalizer->response_db(1_kHz), 0.0);
    EXPECT_FLOAT_EQ(equalizer->band_gain(9), 12.0F);

    wiola::audio::Stage::configure(equalizer, stereo);

    EXPECT_EQ(equalizer->response_db(8_kHz), high_rate_response);
}

TEST(EqualizerResponse, QueriesDoNotAllocateConsumeUpdatesOrChangeFilterHistory)
{
    const auto inspected = wiola::core::Lease<Equalizer>::make(stereo);
    const auto reference = wiola::core::Lease<Equalizer>::make(stereo);

    inspected->set_band_gain(5, 6.0F);
    reference->set_band_gain(5, 6.0F);

    auto actual = samples();
    auto expected = actual;
    inspected->process(actual);
    reference->process(expected);

    inspected->set_band_gain(6, -3.0F);
    reference->set_band_gain(6, -3.0F);

    bool valid{true};

    {
#if WIOLA_TEST_ALLOCATOR_REPLACEMENT
        const wiola::testing::AllocationFailure fail{0};
#endif
        for (int tone = 0; tone <= 24000; tone += 250) {
            const auto response = inspected->response_db(Frequency{static_cast<double>(tone)});
            valid = valid && response && std::isfinite(*response);
        }
    }

    actual = samples();
    expected = actual;
    inspected->process(actual);
    reference->process(expected);

    EXPECT_TRUE(valid);
    EXPECT_EQ(actual, expected);
    EXPECT_FLOAT_EQ(inspected->band_gain(6), -3.0F);
}

// Overlapping boosts must fit without relying on final output clipping.
// A steady-state magnitude budget is still not an arbitrary transient peak guarantee.
TEST(EqualizerResponse, BudgetsOverlappingBoostsWithoutRelyingOnOutputClipping)
{
    const auto equalizer = wiola::core::Lease<Equalizer>::make(stereo);

    equalizer->set_band_gain(5, 12.0F);
    equalizer->set_band_gain(6, 12.0F);

    const Frequency between{std::sqrt(2.0) * 1000.0};
    const auto predicted = equalizer->response_db(between);

    ASSERT_TRUE(predicted);
    EXPECT_LE(*predicted, 0.0001);
    EXPECT_NEAR(*predicted, response_db(equalizer, stereo, between), 0.1);

    wiola::testing::SineSource source{stereo, between, 0.9F};
    std::array<float, 1024> block{};

    for (int index = 0; index < 40; ++index) {
        source.render(block);
        equalizer->process(block);
    }

    float peak{0.0F};

    for (const float sample : block)
        peak = std::max(peak, std::abs(sample));

    EXPECT_LE(peak, 1.0F);
}

TEST(Equalizer, LeavesSamplesUntouchedWhileFlat)
{
    const auto equalizer = wiola::core::Lease<Equalizer>::make(stereo);
    auto buffer{samples()};

    equalizer->set_band_gain(3, 6.0F);
    equalizer->set_band_gain(3, 0.0F);
    equalizer->process(buffer);

    EXPECT_EQ(buffer, samples());
}

/// A lifted band comes out where it was: the room it needed was taken from everything else.
TEST(Equalizer, LiftsABandAboveTheRest)
{
    const auto equalizer = wiola::core::Lease<Equalizer>::make(stereo);

    equalizer->set_band_gain(5, 6.0F);

    const double lifted{response_db(equalizer, stereo, equalizer->band_center(5))};
    const double rest{response_db(equalizer, stereo, equalizer->band_center(0))};

    EXPECT_NEAR(lifted, 0.0, 0.2);
    EXPECT_NEAR(lifted - rest, 6.0, 0.3);
}

TEST(Equalizer, CutsWhatABandIsSetTo)
{
    const auto equalizer = wiola::core::Lease<Equalizer>::make(stereo);

    equalizer->set_band_gain(5, -6.0F);

    EXPECT_NEAR(response_db(equalizer, stereo, equalizer->band_center(5)), -6.0, 0.2);
}

/// A band reaches its neighbors, but by much less than it lifts its own center.
TEST(Equalizer, LeavesTheNextBandMostlyAlone)
{
    const auto equalizer = wiola::core::Lease<Equalizer>::make(stereo);

    equalizer->set_band_gain(5, 6.0F);

    const double lifted{response_db(equalizer, stereo, equalizer->band_center(5))};
    const double neighbor{response_db(equalizer, stereo, equalizer->band_center(6))};
    const double rest{response_db(equalizer, stereo, equalizer->band_center(0))};

    EXPECT_GT(neighbor, rest);
    EXPECT_LT(neighbor, lifted - 3.0);
}

TEST(Equalizer, RefusesMoreThanABandMayDo)
{
    const auto equalizer = wiola::core::Lease<Equalizer>::make(stereo);

    equalizer->set_band_gain(2, 40.0F);

    EXPECT_FLOAT_EQ(equalizer->band_gain(2), 12.0F);

    equalizer->set_band_gain(2, -40.0F);

    EXPECT_FLOAT_EQ(equalizer->band_gain(2), -12.0F);
}

/// A gain outlives the format that could not carry its band.
TEST(Equalizer, RemembersGainsOfBandsAFormatDrops)
{
    const auto equalizer = wiola::core::Lease<Equalizer>::make(stereo);

    equalizer->set_band_gain(9, 6.0F);
    wiola::audio::Stage::configure(equalizer,
        StreamSpec{.sample_rate = 22050_Hz, .num_channels = 2});

    ASSERT_EQ(equalizer->num_bands(), 9u);
    EXPECT_FLOAT_EQ(equalizer->band_gain(9), 6.0F);

    wiola::audio::Stage::configure(equalizer, stereo);

    const double restored{response_db(equalizer, stereo, equalizer->band_center(9))};
    const double rest{response_db(equalizer, stereo, equalizer->band_center(0))};

    EXPECT_NEAR(restored - rest, 6.0, 0.5);
}

/// The cut is what a boost needs, so a lifted band comes out where it was and everything else
/// comes down around it.
TEST(Equalizer, TakesTheRoomABoostNeeds)
{
    const auto equalizer = wiola::core::Lease<Equalizer>::make(stereo);

    equalizer->set_band_gain(5, 6.0F);
    run_once(equalizer);

    EXPECT_FLOAT_EQ(equalizer->preamp(), -6.0F);
    EXPECT_NEAR(response_db(equalizer, stereo, equalizer->band_center(5)), 0.0, 0.5);
}

/// Only a lift needs room: cutting a band asks for none.
TEST(Equalizer, TakesNoRoomForACut)
{
    const auto equalizer = wiola::core::Lease<Equalizer>::make(stereo);

    equalizer->set_band_gain(5, -6.0F);
    run_once(equalizer);

    EXPECT_FLOAT_EQ(equalizer->preamp(), 0.0F);
}

/// Separated peaks need only the room their combined response actually uses.
TEST(Equalizer, BudgetsTheCombinedResponseInsteadOfAddingUnrelatedPeaks)
{
    const auto equalizer = wiola::core::Lease<Equalizer>::make(stereo);

    equalizer->set_band_gain(2, 3.0F);
    equalizer->set_band_gain(5, 9.0F);
    run_once(equalizer);

    EXPECT_GT(equalizer->preamp(), -9.5F);
    EXPECT_LE(equalizer->preamp(), -9.0F);
}

TEST(Equalizer, RunsNeitherBandsNorPreampWhileTurnedOff)
{
    const auto equalizer = wiola::core::Lease<Equalizer>::make(stereo);
    auto buffer{samples()};

    equalizer->set_band_gain(5, 6.0F);
    equalizer->set_enabled(false);
    equalizer->process(buffer);

    EXPECT_EQ(buffer, samples());
}

TEST(Equalizer, AcceptsNothingToDo)
{
    const auto equalizer = wiola::core::Lease<Equalizer>::make(stereo);

    equalizer->set_band_gain(5, 6.0F);
    equalizer->process(std::span<float>{});

    EXPECT_FLOAT_EQ(equalizer->preamp(), -6.0F);
}

TEST(Equalizer, PreparesUpdatedPreampBeforeProcessing)
{
    const auto equalizer = wiola::core::Lease<Equalizer>::make(stereo);

    equalizer->set_band_gain(5, 6.0F);

    EXPECT_FLOAT_EQ(equalizer->preamp(), -6.0F);
}

TEST(Equalizer, IgnoresANonFiniteGain)
{
    const auto equalizer = wiola::core::Lease<Equalizer>::make(stereo);

    equalizer->set_band_gain(5, std::numeric_limits<float>::quiet_NaN());

    EXPECT_FLOAT_EQ(equalizer->band_gain(5), 0.0F);
    EXPECT_FLOAT_EQ(equalizer->preamp(), 0.0F);
}

TEST(Equalizer, PublishesCoherentBanksDuringRapidUpdates)
{
    const auto equalizer = wiola::core::Lease<Equalizer>::make(stereo);
    std::atomic<bool> start{false};
    std::atomic<bool> done{false};
    bool finite{true};

    std::thread writer{[&] {
        start.wait(false, std::memory_order_acquire);

        for (std::size_t iteration = 0; iteration < 2000; ++iteration) {
            for (std::size_t band = 0; band < equalizer->layout().count; ++band)
                equalizer->set_band_gain(band, iteration % 2 == 0 ? 6.0F : -6.0F);
        }

        done.store(true, std::memory_order_release);
        done.notify_one();
    }};

    start.store(true, std::memory_order_release);
    start.notify_one();

    while (!done.load(std::memory_order_acquire)) {
        std::array<float, 256> block{};
        block.fill(0.125F);
        equalizer->process(block);
        finite = finite && std::all_of(block.begin(), block.end(), [](float sample) {
            return std::isfinite(sample);
        });
    }

    writer.join();

    EXPECT_TRUE(finite);
}

TEST(Equalizer, RetainsItsAuthoredPolicyAcrossStreamReconfiguration)
{
    EqualizerConfig config;
    config.max_band_gain_db = 6.0F;

    const auto equalizer = wiola::core::Lease<Equalizer>::make(stereo, config);

    config.max_band_gain_db = 3.0F;
    wiola::audio::Stage::configure(equalizer,
        {.sample_rate = Frequency{24000.0}, .num_channels = 1});

    EXPECT_FLOAT_EQ(equalizer->config().max_band_gain_db, 6.0F);

    equalizer->set_band_gain(0, 12.0F);
    EXPECT_FLOAT_EQ(equalizer->band_gain(0), 6.0F);
}

TEST(Equalizer, IgnoresAnOutOfRangeBandWithoutChangingAcceptedGains)
{
    const auto equalizer = wiola::core::Lease<Equalizer>::make(stereo);
    equalizer->set_band_gain(0, 3.0F);

    const float preamp = equalizer->preamp();
    const auto outside = equalizer->layout().count;

    equalizer->set_band_gain(outside, 12.0F);

    EXPECT_FLOAT_EQ(equalizer->band_gain(outside), 0.0F);
    EXPECT_FLOAT_EQ(equalizer->band_gain(0), 3.0F);
    EXPECT_FLOAT_EQ(equalizer->preamp(), preamp);
}

#if WIOLA_TEST_ALLOCATOR_REPLACEMENT
TEST(Equalizer, FailedStreamPreparationPreservesTheActiveState)
{
    constexpr StreamSpec replacement{.sample_rate = 22050_Hz, .num_channels = 8};
    bool observed_failure{false};

    for (std::size_t after{0};; ++after) {
        const auto equalizer = wiola::core::Lease<Equalizer>::make(stereo);
        const auto reference = wiola::core::Lease<Equalizer>::make(stereo);

        for (const auto& instance : {equalizer, reference}) {
            instance->set_band_gain(5, -6.0F);
            instance->set_band_gain(9, 3.0F);
        }

        auto history{samples()};
        auto reference_history{history};

        equalizer->process(history);
        reference->process(reference_history);

        const auto accepted_preamp = equalizer->preamp();
        const auto* config{&equalizer->config()};
        const auto* layout{&equalizer->layout()};
        bool failed{false};
        {
            const wiola::testing::AllocationFailure failure{after};
            try {
                wiola::audio::Stage::configure(equalizer, replacement);
            } catch (const std::bad_alloc&) {
                failed = true;
            }
        }

        if (!failed) {
            EXPECT_TRUE(observed_failure);
            EXPECT_EQ(equalizer->num_bands(), 9u);
            EXPECT_FLOAT_EQ(equalizer->band_gain(9), 3.0F);

            break;
        }

        observed_failure = true;
        EXPECT_EQ(&equalizer->config(), config);
        EXPECT_EQ(&equalizer->layout(), layout);
        EXPECT_EQ(equalizer->num_bands(), 10u);
        EXPECT_FLOAT_EQ(equalizer->preamp(), accepted_preamp);
        EXPECT_FLOAT_EQ(equalizer->band_gain(5), -6.0F);
        EXPECT_FLOAT_EQ(equalizer->band_gain(9), 3.0F);
        EXPECT_TRUE(equalizer->enabled());

        auto next{samples()};
        auto expected{next};

        equalizer->process(next);
        reference->process(expected);
        EXPECT_EQ(next, expected);

        wiola::audio::Stage::configure(equalizer, replacement);
        EXPECT_EQ(equalizer->num_bands(), 9u);
        EXPECT_FLOAT_EQ(equalizer->preamp(), 0.0F);
        EXPECT_FLOAT_EQ(equalizer->band_gain(9), 3.0F);
    }
}
#endif

TEST(Equalizer, ReconfigurationKeepsConfigurationReferencesAndDisabledSettings)
{
    const auto equalizer = wiola::core::Lease<Equalizer>::make(stereo);
    const auto* config{&equalizer->config()};
    const auto* layout{&equalizer->layout()};

    equalizer->set_band_gain(5, 6.0F);
    equalizer->set_enabled(false);

    wiola::audio::Stage::configure(equalizer, {.sample_rate = 22050_Hz, .num_channels = 1});

    EXPECT_EQ(&equalizer->config(), config);
    EXPECT_EQ(&equalizer->layout(), layout);
    EXPECT_FALSE(equalizer->enabled());
    EXPECT_FLOAT_EQ(equalizer->band_gain(5), 6.0F);

    auto untouched{samples()};
    equalizer->process(untouched);
    EXPECT_EQ(untouched, samples());

    equalizer->set_enabled(true);
    EXPECT_NEAR(response_db(equalizer, {.sample_rate = 22050_Hz, .num_channels = 1},
                    equalizer->band_center(0)),
        -6.0, 0.3);
}

TEST(Equalizer, DiscontinuityResetClearsHistoryWithoutChangingSettingsOrAllocating)
{
    const auto equalizer = wiola::core::Lease<wiola::audio::Equalizer>::make(stereo);
    equalizer->set_band_gain(2, 6.0F);
    std::array<float, 8> impulse{1.0F, 1.0F};
    equalizer->process(impulse);
    std::array<float, 8> tail{};
    equalizer->process(tail);
    EXPECT_TRUE(std::ranges::any_of(tail, [](float value) { return value != 0.0F; }));

    {
#if WIOLA_TEST_ALLOCATOR_REPLACEMENT
        const wiola::testing::AllocationFailure fail{0};
#endif
        equalizer->reset();
    }
    tail.fill(0.0F);
    equalizer->process(tail);

    for (const auto value : tail)
        EXPECT_FLOAT_EQ(value, 0.0F);

    EXPECT_FLOAT_EQ(equalizer->band_gain(2), 6.0F);
    EXPECT_TRUE(equalizer->enabled());
}

TEST(EqualizerResponse, BoostingTheDefaultBandsKeepsRenderedMusicAudible)
{
    const auto equalizer = wiola::core::Lease<Equalizer>::make(stereo);
    for (std::size_t band = 0; band < equalizer->program().count; ++band)
        equalizer->set_band_gain(band, 9.0F);

    // The former sum-of-maxima policy removed 90 dB here, making music inaudible.
    EXPECT_GT(equalizer->preamp(), -24.0F);
    EXPECT_GT(response_db(equalizer, stereo, 1_kHz), -3.0);
    EXPECT_LE(response_db(equalizer, stereo, 1_kHz), 0.1);
}

TEST(EqualizerResponse, IdenticalOverlappingBandsStillReserveTheirFullCombinedGain)
{
    const auto equalizer = wiola::core::Lease<Equalizer>::make(stereo);
    auto program = equalizer->program();
    for (auto& band : std::span{program.bands}.first(program.count)) {
        band.frequency = 1_kHz;
        band.gain_db = 6.0F;
    }
    ASSERT_TRUE(equalizer->apply_program(program));

    EXPECT_NEAR(equalizer->preamp(), -60.0F, 1e-4);
    EXPECT_NEAR(response_db(equalizer, stereo, 1_kHz), 0.0, 0.1);
}

TEST(EqualizerResponse, MixedResonantFiltersStayBelowUnityAcrossTheSpectrum)
{
    for (const auto rate : {8_kHz, 48_kHz, 96_kHz}) {
        const StreamSpec spec{.sample_rate = rate, .num_channels = 2};
        const auto equalizer = wiola::core::Lease<Equalizer>::make(spec);
        wiola::audio::EqualizerProgram program;
        for (const auto kind : {wiola::audio::FilterKind::bell, wiola::audio::FilterKind::low_shelf,
                 wiola::audio::FilterKind::high_shelf, wiola::audio::FilterKind::high_pass,
                 wiola::audio::FilterKind::low_pass, wiola::audio::FilterKind::notch}) {
            const auto index = program.count++;
            program.bands[index] = {.id = {index + 1},
                .kind = kind,
                .frequency = Frequency{rate.hz() * (0.001 + index * 0.08)},
                .gain_db = index % 2 ? -6.0F : 12.0F,
                .quality = 20.0};
        }
        ASSERT_TRUE(equalizer->apply_program(program));
        for (int step = 0; step <= 6000; ++step) {
            const Frequency tone{rate.hz() / 2.0 * step / 6000.0};
            const auto response = equalizer->response_db(tone);
            ASSERT_TRUE(response);
            EXPECT_LE(*response, 1e-4) << "rate=" << rate.hz() << " tone=" << tone.hz();
        }
        EXPECT_GT(equalizer->preamp(), -80.0F);
    }
}

TEST(EqualizerResponse, ReciprocalBandsDoNotLoseVolumeToTheHeadroomWorkLimit)
{
    using namespace wiola::audio;

    for (const std::size_t count : {2U, 16U, 64U}) {
        const auto equalizer = wiola::core::Lease<Equalizer>::make(stereo);
        EqualizerProgram program;
        program.count = count;

        for (std::size_t index = 0; index < count; ++index)
            program.bands[index] = {.id = {index + 1},
                .frequency = Frequency{20.0 *
                    std::pow(1000.0,
                        static_cast<double>(index / 2) / std::max(1.0, count / 2.0 - 1.0))},
                .gain_db = index % 2 == 0 ? 12.0F : -12.0F,
                .quality = 20.0};

        ASSERT_TRUE(equalizer->apply_program(program));
        EXPECT_GE(equalizer->preamp(), -0.05F);
        EXPECT_LE(equalizer->preamp(), 0.0F);

        for (std::size_t point = 0; point <= 6000; ++point) {
            const auto frequency = Frequency{20.0 * std::pow(1000.0, point / 6000.0)};
            const auto response = equalizer->response_db(frequency);
            ASSERT_TRUE(response);
            EXPECT_NEAR(*response, 0.0, 0.05);
            EXPECT_LE(*response, 0.00001);
        }
    }
}
