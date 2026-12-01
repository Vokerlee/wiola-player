/**
 * @file
 * @brief One second-order section.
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

#include <gtest/gtest.h>

#if defined(__SSE__)
#include <xmmintrin.h>
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>

namespace {

using namespace wiola::audio;
using namespace wiola::units;
constexpr wiola::pcm::StreamSpec stereo{.sample_rate = 48_kHz, .num_channels = 2};

EqualizerProgram example()
{
    EqualizerProgram program;
    program.count = 2;
    program.bands[0] = {.id = {10},
        .kind = FilterKind::low_shelf,
        .frequency = 100_Hz,
        .gain_db = 6.0F,
        .quality = 0.7071067811865476};
    program.bands[1] = {.id = {20},
        .kind = FilterKind::high_pass,
        .frequency = 30_Hz,
        .quality = 0.7071067811865476};
    return program;
}

TEST(EqualizerProgram, ValidatesCapacityIdentitiesAndEveryBandParameter)
{
    auto program = example();
    EXPECT_TRUE(program.valid(12.0F));
    EXPECT_EQ(program.view().size(), 2U);

    for (const auto invalid_limit : {0.0F, -1.0F, std::numeric_limits<float>::quiet_NaN()})
        EXPECT_FALSE(program.valid(invalid_limit));

    program.count = EqualizerProgram::capacity + 1;
    EXPECT_FALSE(program.valid(12.0F));
    EXPECT_EQ(program.view().size(), EqualizerProgram::capacity);

    program = example();
    program.bands[1].id = program.bands[0].id;
    EXPECT_FALSE(program.valid(12.0F));
    program.bands[1].id = {};
    EXPECT_FALSE(program.valid(12.0F));

    for (const double value : {0.0, -1.0, std::numeric_limits<double>::infinity(),
             std::numeric_limits<double>::quiet_NaN()}) {
        program = example();
        program.bands[0].frequency = Frequency{value};
        EXPECT_FALSE(program.valid(12.0F));
        program = example();
        program.bands[0].quality = value;
        EXPECT_FALSE(program.valid(12.0F));
    }

    program = example();
    program.bands[0].quality = EqualizerProgram::maximum_quality + 1.0;
    EXPECT_FALSE(program.valid(12.0F));
    program = example();
    program.bands[0].gain_db = 13.0F;
    EXPECT_FALSE(program.valid(12.0F));
    program.bands[0].gain_db = std::numeric_limits<float>::quiet_NaN();
    EXPECT_FALSE(program.valid(12.0F));
    program = example();
    program.bands[0].kind = static_cast<FilterKind>(999);
    EXPECT_FALSE(program.valid(12.0F));
}

TEST(EqualizerProgram, SupportsEveryFilterTypeAndEmptyPrograms)
{
    for (const auto kind : {FilterKind::bell, FilterKind::low_shelf, FilterKind::high_shelf,
             FilterKind::high_pass, FilterKind::low_pass, FilterKind::notch}) {
        auto program = example();
        program.bands[0].kind = kind;
        EXPECT_TRUE(program.valid(12.0F));
    }

    EXPECT_TRUE(EqualizerProgram{}.valid(12.0F));
}

TEST(EqualizerProgram, OwnsAcceptedProgramsAndRejectsChangesAsAWhole)
{
    const auto equalizer = wiola::core::Lease<Equalizer>::make(stereo);
    auto program = example();
    ASSERT_TRUE(equalizer->apply_program(program));
    const auto accepted = equalizer->program();
    const auto response = equalizer->response_db(1_kHz);

    program.bands[0].gain_db = -3.0F;
    program.bands[1].quality = -1.0;

    EXPECT_FALSE(equalizer->apply_program(program));
    EXPECT_EQ(equalizer->program(), accepted);
    EXPECT_EQ(equalizer->response_db(1_kHz), response);
    EXPECT_EQ(equalizer->stream_spec(), stereo);
    EXPECT_FALSE(equalizer->band_active(EqualizerProgram::capacity));
}

TEST(EqualizerProgram, PreservesArbitraryBandOrderAndInactiveSettingsAcrossStreams)
{
    const auto equalizer = wiola::core::Lease<Equalizer>::make(stereo);
    auto program = example();
    program.bands[0].frequency = 16_kHz;
    program.bands[1].frequency = 100_Hz;
    ASSERT_TRUE(equalizer->apply_program(program));

    wiola::audio::Stage::configure(equalizer, {.sample_rate = 8_kHz, .num_channels = 1});

    EXPECT_FALSE(equalizer->band_active(0));
    EXPECT_TRUE(equalizer->band_active(1));
    EXPECT_EQ(equalizer->num_bands(), 1U);
    EXPECT_EQ(equalizer->program(), program);

    wiola::audio::Stage::configure(equalizer, stereo);
    EXPECT_TRUE(equalizer->band_active(0));
    EXPECT_EQ(equalizer->num_bands(), 2U);

    program.bands[1].enabled = false;
    ASSERT_TRUE(equalizer->apply_program(program));
    EXPECT_EQ(equalizer->num_bands(), 1U);
}

TEST(EqualizerProgram, CanGrowToCapacityWithoutCallbackAllocations)
{
    const auto equalizer = wiola::core::Lease<Equalizer>::make(stereo);
    EqualizerProgram program;
    program.count = EqualizerProgram::capacity;

    for (std::size_t index = 0; index < program.count; ++index)
        program.bands[index] = {.id = {index + 1},
            .frequency = Frequency{100.0 + index * 10.0},
            .gain_db = -0.1F};

    bool applied{false};
    std::array<float, 1024> samples{};
    {
#if WIOLA_TEST_ALLOCATOR_REPLACEMENT
        const wiola::testing::AllocationFailure failure{0};
#endif
        applied = equalizer->apply_program(program);
        equalizer->process(samples);
    }

    EXPECT_TRUE(applied);
    EXPECT_EQ(equalizer->num_bands(), EqualizerProgram::capacity);
    EXPECT_TRUE(std::ranges::all_of(samples, [](float value) { return std::isfinite(value); }));

    ASSERT_TRUE(equalizer->apply_program({}));
    samples.fill(0.25F);
    equalizer->process(samples);
    samples.fill(0.25F);
    equalizer->process(samples);
    EXPECT_EQ(samples.front(), 0.25F);
}

} // namespace

TEST(EqualizerTransitions, RenderingIsIndependentOfCallbackChunkBoundaries)
{
    const auto continuous = wiola::core::Lease<wiola::audio::Equalizer>::make(stereo);
    const auto fragmented = wiola::core::Lease<wiola::audio::Equalizer>::make(stereo);
    auto program = example();
    ASSERT_TRUE(continuous->apply_program(program));
    ASSERT_TRUE(fragmented->apply_program(program));

    std::array<float, 2048> first{};
    first[0] = first[1] = 0.5F;
    auto second = first;
    continuous->process(first);

    for (std::size_t offset = 0; offset < second.size();) {
        const auto count = std::min(std::size_t{34}, second.size() - offset);
        fragmented->process(std::span{second}.subspan(offset, count));
        offset += count;
    }

    EXPECT_EQ(first, second);
}

TEST(EqualizerTransitions, BypassReentryResetAndRapidRetargetingStayFinite)
{
    const auto equalizer = wiola::core::Lease<wiola::audio::Equalizer>::make(stereo);
    auto program = example();
    std::array<float, 66> samples{};

    for (int iteration = 0; iteration < 200; ++iteration) {
        program.enabled = iteration % 3 != 0;
        program.bands[0].kind = iteration % 2 ? FilterKind::low_shelf : FilterKind::high_pass;
        program.bands[0].frequency = Frequency{30.0 + iteration};
        ASSERT_TRUE(equalizer->apply_program(program));
        samples.fill(0.1F);
        equalizer->process(samples);
        EXPECT_TRUE(std::ranges::all_of(samples,
            [](float sample) { return std::isfinite(sample) && std::abs(sample) < 1.0F; }));
    }

    equalizer->reset();
    samples.fill(0.0F);
    equalizer->process(samples);
    EXPECT_TRUE(std::ranges::all_of(samples, [](float sample) { return sample == 0.0F; }));
}

TEST(EqualizerProgram, RejectsNumericallyUnrepresentableFiltersBeforePublishing)
{
    EqualizerConfig config;
    config.max_band_gain_db = std::numeric_limits<float>::max();
    const auto equalizer = wiola::core::Lease<Equalizer>::make(stereo, config);
    const auto original = equalizer->program();
    EqualizerProgram proposed;
    proposed.count = 1;
    proposed.bands[0] = {.id = {1}, .frequency = 1_kHz, .gain_db = config.max_band_gain_db};

    EXPECT_FALSE(equalizer->apply_program(proposed));
    EXPECT_EQ(equalizer->program(), original);
}

TEST(EqualizerTransitions, IdenticalCommandsPreserveWarmedOutputExactly)
{
    for (int command = 0; command < 4; ++command) {
        const auto reference = wiola::core::Lease<Equalizer>::make(stereo);
        const auto edited = wiola::core::Lease<Equalizer>::make(stereo);
        EqualizerProgram program;
        program.count = 1;
        program.bands[0] = {.id = {1}, .frequency = 100_Hz, .gain_db = 12.0F, .quality = 20.0};
        ASSERT_TRUE(reference->apply_program(program));
        ASSERT_TRUE(edited->apply_program(program));

        std::array<float, 512> actual{}, expected{};

        for (std::size_t block = 0; block < 104; ++block) {
            for (std::size_t frame = 0; frame < actual.size() / 2; ++frame) {
                const auto sample = static_cast<float>(0.25 *
                    std::sin(2.0 * std::numbers::pi * 100.0 *
                        static_cast<double>(block * 256 + frame) / 48000.0));
                actual[frame * 2] = actual[frame * 2 + 1] = sample;
            }
            expected = actual;

            if (block == 100) {
                if (command == 0)
                    ASSERT_TRUE(edited->apply_program(program));
                else if (command == 1)
                    edited->set_enabled(true);
                else
                    edited->set_band_gain(0, command == 2 ? 12.0F : 13.0F);
            }

            reference->process(expected);
            edited->process(actual);
            EXPECT_EQ(actual, expected) << "command " << command << ", block " << block;
        }
    }
}

TEST(EqualizerProgram, WideCascadesRemainAudibleInTheDeviceFloatingPointMode)
{
    for (const auto kind : {FilterKind::bell, FilterKind::high_pass}) {
        const auto equalizer = wiola::core::Lease<Equalizer>::make(stereo);
        EqualizerProgram program;
        program.count = EqualizerProgram::capacity;

        for (std::size_t index = 0; index < program.count; ++index)
            program.bands[index] = {.id = {index + 1},
                .kind = kind,
                .frequency = 1_kHz,
                .gain_db = 12.0F,
                .quality = 20.0};

        ASSERT_TRUE(equalizer->apply_program(program));
        const auto predicted = equalizer->response_db(1_kHz);
        ASSERT_TRUE(predicted);
        ASSERT_TRUE(std::isfinite(*predicted));

        std::array<float, 512> samples{};
        double plain{0.0}, shaped{0.0};

        for (std::size_t block = 0; block < 400; ++block) {
            for (std::size_t frame = 0; frame < samples.size() / 2; ++frame) {
                const auto sample = static_cast<float>(0.25 *
                    std::sin(2.0 * std::numbers::pi * 1000.0 *
                        static_cast<double>(block * 256 + frame) / 48000.0));
                samples[frame * 2] = samples[frame * 2 + 1] = sample;
                if (block >= 350)
                    plain += 2.0 * sample * sample;
            }

#if defined(__SSE__)
            const auto previous = _mm_getcsr();
            _mm_setcsr(previous | 0x8040);
#endif
            equalizer->process(samples);
#if defined(__SSE__)
            _mm_setcsr(previous);
#endif

            if (block >= 350) {
                for (const auto sample : samples)
                    shaped += static_cast<double>(sample) * sample;
            }
        }

        EXPECT_GT(shaped, 0.0);
        EXPECT_NEAR(10.0 * std::log10(shaped / plain), *predicted, 0.05);
    }
}

TEST(EqualizerProgram, RejectsCascadesBeyondTheWorkingRangeWithoutChangingSettings)
{
    const auto equalizer =
        wiola::core::Lease<Equalizer>::make(stereo, EqualizerConfig{.max_band_gain_db = 100.0F});
    const auto original = equalizer->program();
    EqualizerProgram program;
    program.count = EqualizerProgram::capacity;

    for (std::size_t index = 0; index < program.count; ++index)
        program.bands[index] = {.id = {index + 1}, .frequency = 1_kHz, .gain_db = 100.0F};

    EXPECT_FALSE(equalizer->apply_program(program));
    EXPECT_EQ(equalizer->program(), original);
}

TEST(EqualizerTransitions, SmallEditsPreserveLowFrequencyEnergyAndSampleContinuity)
{
    for (const auto frequency : {31.25_Hz, 100_Hz}) {
        for (const double quality : {1.0, 20.0}) {
            for (const bool whole_program : {false, true}) {
                const auto reference = wiola::core::Lease<Equalizer>::make(stereo);
                const auto edited = wiola::core::Lease<Equalizer>::make(stereo);
                EqualizerProgram program;
                program.count = 1;
                program.bands[0] = {.id = {1},
                    .frequency = frequency,
                    .gain_db = 12.0F,
                    .quality = quality};
                ASSERT_TRUE(reference->apply_program(program));
                ASSERT_TRUE(edited->apply_program(program));

                std::array<float, 512> actual{}, expected{};
                double plain{0.0}, shaped{0.0}, error{0.0};

                for (std::size_t block = 0; block < 104; ++block) {
                    for (std::size_t frame = 0; frame < actual.size() / 2; ++frame) {
                        const auto sample = static_cast<float>(0.25 *
                            std::sin(2.0 * std::numbers::pi * frequency.hz() *
                                static_cast<double>(block * 256 + frame) / 48000.0));
                        actual[frame * 2] = actual[frame * 2 + 1] = sample;
                    }
                    expected = actual;

                    if (block == 100) {
                        program.bands[0].gain_db = 11.9F;
                        if (whole_program)
                            ASSERT_TRUE(edited->apply_program(program));
                        else
                            edited->set_band_gain(0, 11.9F);
                    }

                    reference->process(expected);
                    edited->process(actual);

                    if (block >= 100) {
                        for (std::size_t index = 0; index < actual.size(); ++index) {
                            plain += static_cast<double>(expected[index]) * expected[index];
                            shaped += static_cast<double>(actual[index]) * actual[index];
                            error = std::max(error,
                                std::abs(static_cast<double>(actual[index]) - expected[index]));
                        }
                    }
                }

                EXPECT_LT(error, 0.015);
                EXPECT_NEAR(10.0 * std::log10(shaped / plain), 0.0, 0.25);
            }
        }
    }
}

TEST(EqualizerTransitions, ActivatingAPackedBandRetainsTheOtherBandsHistory)
{
    const auto reference = wiola::core::Lease<Equalizer>::make(stereo);
    const auto edited = wiola::core::Lease<Equalizer>::make(stereo);
    EqualizerProgram program;
    program.count = EqualizerProgram::capacity;

    for (std::size_t index = 0; index < program.count; ++index)
        program.bands[index] = {.id = {index + 1}, .frequency = 200_Hz};
    program.bands.back().frequency = 100_Hz;
    program.bands.back().gain_db = 12.0F;
    program.bands.back().quality = 20.0;
    ASSERT_TRUE(reference->apply_program(program));
    ASSERT_TRUE(edited->apply_program(program));
    EXPECT_EQ(edited->num_bands(), EqualizerProgram::capacity);
    EXPECT_EQ(edited->program(), program);

    std::array<float, 512> actual{}, expected{};
    double error{0.0};

    for (std::size_t block = 0; block < 104; ++block) {
        for (std::size_t frame = 0; frame < actual.size() / 2; ++frame) {
            const auto sample = static_cast<float>(0.25 *
                std::sin(2.0 * std::numbers::pi * 100.0 * static_cast<double>(block * 256 + frame) /
                    48000.0));
            actual[frame * 2] = actual[frame * 2 + 1] = sample;
        }
        expected = actual;

        if (block == 100)
            edited->set_band_gain(0, -0.1F);

        reference->process(expected);
        edited->process(actual);

        if (block >= 100) {
            for (std::size_t index = 0; index < actual.size(); ++index)
                error =
                    std::max(error, std::abs(static_cast<double>(actual[index]) - expected[index]));
        }
    }

    EXPECT_LT(error, 0.015);
    EXPECT_EQ(edited->num_bands(), EqualizerProgram::capacity);
}
