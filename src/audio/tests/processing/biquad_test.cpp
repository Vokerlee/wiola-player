/**
 * @file
 * @brief Tests for one second-order section.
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

#include <processing/biquad.hpp>
#include <wiola/media/stream_spec.hpp>
#include <wiola/units.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <vector>

namespace {

using wiola::audio::Biquad;
using wiola::audio::BiquadCoefficients;
using wiola::pcm::Frames;
using wiola::pcm::StreamSpec;
using namespace wiola::units;

constexpr StreamSpec stereo{.sample_rate = 48_kHz, .num_channels = 2};

/// A sine at `tone`, the same in every channel, written over `block` from frame `at`.
void write_tone(std::vector<float>& block, StreamSpec spec, Frequency tone, std::size_t at)
{
    const double step{2.0 * std::numbers::pi * tone.hz() / spec.sample_rate.hz()};
    const std::size_t num_frames{block.size() / spec.num_channels};

    for (std::size_t frame = 0; frame < num_frames; ++frame) {
        const auto value =
            static_cast<float>(0.5 * std::sin(step * static_cast<double>(at + frame)));

        for (std::size_t channel = 0; channel < spec.num_channels; ++channel)
            block[(frame * spec.num_channels) + channel] = value;
    }
}

double energy_of(const std::vector<float>& block)
{
    double total{0.0};

    for (const float sample : block)
        total += static_cast<double>(sample) * sample;

    return total;
}

/// Level a section leaves a sine at `tone` with, in decibels against the sine's own level. The
/// early blocks are the section settling, so only the last one is measured.
double response_db(BiquadCoefficients coefficients, StreamSpec spec, Frequency tone)
{
    constexpr std::size_t num_blocks{40};
    constexpr std::size_t num_frames{512};

    Biquad filter;
    filter.configure(coefficients, spec.num_channels);

    std::vector<float> block(spec.samples_per(Frames{num_frames}));
    double plain{0.0};
    double shaped{0.0};

    for (std::size_t i = 0; i < num_blocks; ++i) {
        write_tone(block, spec, tone, i * num_frames);
        const double reference = energy_of(block);

        filter.process(block);

        if (i >= num_blocks / 2) {
            plain += reference;
            shaped += energy_of(block);
        }
    }

    return 10.0 * std::log10(shaped / plain);
}

BiquadCoefficients peaking(Frequency center, double quality, double gain_db)
{
    return BiquadCoefficients::peaking(stereo, center, quality, gain_db);
}

} // namespace

TEST(BiquadResponse, IdentityIncludesDcAndNyquist)
{
    const BiquadCoefficients identity;

    for (const Frequency tone : {0_Hz, 1_kHz, 24_kHz}) {
        const auto response = identity.response_db(stereo, tone);

        ASSERT_TRUE(response);
        EXPECT_DOUBLE_EQ(*response, 0.0);
    }
}

TEST(BiquadResponse, RejectsInvalidFrequencyDomains)
{
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double infinity = std::numeric_limits<double>::infinity();
    const BiquadCoefficients identity;

    for (const double rate : {0.0, -1.0, nan, infinity}) {
        const StreamSpec invalid{.sample_rate = Frequency{rate}, .num_channels = 2};

        EXPECT_FALSE(identity.response_db(invalid, 1_kHz));
    }

    for (const double tone : {-1.0, 24001.0, nan, infinity})
        EXPECT_FALSE(identity.response_db(stereo, Frequency{tone}));
}

TEST(BiquadResponse, RejectsEveryNonFiniteCoefficient)
{
    constexpr std::array members{&BiquadCoefficients::b0, &BiquadCoefficients::b1,
        &BiquadCoefficients::b2, &BiquadCoefficients::a1, &BiquadCoefficients::a2};

    for (const auto member : members) {
        for (const float invalid :
            {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity()}) {
            BiquadCoefficients coefficients;
            coefficients.*member = invalid;

            EXPECT_FALSE(coefficients.response_db(stereo, 1_kHz));
        }
    }
}

TEST(BiquadResponse, DistinguishesAResponseZeroFromAnUndefinedPole)
{
    const BiquadCoefficients zero{.b0 = 0.0F};
    const BiquadCoefficients pole{.a1 = -1.0F};
    const BiquadCoefficients nyquist_pole{.a1 = 1.0F};
    const BiquadCoefficients nyquist_zero{.b1 = 1.0F};
    const auto silence = zero.response_db(stereo, 1_kHz);

    ASSERT_TRUE(silence);
    EXPECT_EQ(*silence, -std::numeric_limits<double>::infinity());
    EXPECT_FALSE(pole.response_db(stereo, 0_Hz));
    EXPECT_FALSE(nyquist_pole.response_db(stereo, 24_kHz));

    const auto edge_silence = nyquist_zero.response_db(stereo, 24_kHz);

    ASSERT_TRUE(edge_silence);
    EXPECT_EQ(*edge_silence, -std::numeric_limits<double>::infinity());
}

TEST(BiquadResponse, PeakingSectionsReturnToUnityAtDcAndNyquist)
{
    for (const double gain : {-12.0, 6.0, 12.0}) {
        const auto coefficients = peaking(1_kHz, 1.0, gain);

        for (const Frequency tone : {0_Hz, 24_kHz}) {
            const auto response = coefficients.response_db(stereo, tone);

            ASSERT_TRUE(response);
            EXPECT_NEAR(*response, 0.0, 0.0001);
        }
    }
}

TEST(BiquadResponse, MatchesRenderedTonesAcrossRatesWidthsAndGains)
{
    for (const Frequency rate : {8_kHz, 44100_Hz, 48_kHz, 96_kHz}) {
        const StreamSpec spec{.sample_rate = rate, .num_channels = 2};

        for (const double center_share : {0.02, 0.1, 0.39}) {
            const Frequency center = rate * center_share;

            for (const double quality : {0.5, 1.0, 4.0}) {
                for (const double gain : {-12.0, 0.0, 12.0}) {
                    const auto coefficients =
                        BiquadCoefficients::peaking(spec, center, quality, gain);

                    for (const double tone_share : {0.5, 1.0, 1.2}) {
                        const Frequency tone = center * tone_share;
                        const auto response = coefficients.response_db(spec, tone);

                        ASSERT_TRUE(response);
                        EXPECT_NEAR(*response, response_db(coefficients, spec, tone), 0.1)
                            << "rate=" << rate.hz() << " center=" << center.hz() << " Q=" << quality
                            << " gain=" << gain << " tone=" << tone.hz();
                    }
                }
            }
        }
    }
}

TEST(Biquad, LeavesSamplesAloneBeforeItIsConfigured)
{
    Biquad filter;
    std::array block{1.0F, -0.5F, 0.25F, 0.0F};
    const auto untouched = block;

    filter.process(block);

    EXPECT_EQ(block, untouched);
}

/// The section that multiplies by one is what a default is for.
TEST(Biquad, LeavesSamplesAloneByDefault)
{
    Biquad filter;
    filter.configure(BiquadCoefficients{}, stereo.num_channels);

    std::array block{1.0F, -0.5F, 0.25F, 0.0F};
    const auto untouched = block;

    filter.process(block);

    EXPECT_EQ(block, untouched);
}

/// Asking for no lift and no cut is asking for nothing to happen, at every frequency.
TEST(Biquad, LeavesEveryToneAloneAtNoGain)
{
    for (const Frequency tone : {100_Hz, 1_kHz, 8_kHz})
        EXPECT_NEAR(response_db(peaking(1_kHz, 1.0, 0.0), stereo, tone), 0.0, 0.01)
            << "at " << tone.hz() << " Hz";
}

TEST(Biquad, LiftsAToneAtItsCenter)
{
    EXPECT_NEAR(response_db(peaking(1_kHz, 1.0, 6.0), stereo, 1_kHz), 6.0, 0.2);
}

TEST(Biquad, CutsAToneAtItsCenter)
{
    EXPECT_NEAR(response_db(peaking(1_kHz, 1.0, -6.0), stereo, 1_kHz), -6.0, 0.2);
}

/// A band is a band: what it does falls away from its center.
TEST(Biquad, LeavesADistantToneAlone)
{
    EXPECT_NEAR(response_db(peaking(1_kHz, 1.0, 12.0), stereo, 60_Hz), 0.0, 0.5);
}

TEST(Biquad, ReachesLessFarAsQualityRises)
{
    const double wide{response_db(peaking(1_kHz, 1.0, 12.0), stereo, 2_kHz)};
    const double narrow{response_db(peaking(1_kHz, 4.0, 12.0), stereo, 2_kHz)};

    EXPECT_GT(wide, narrow);

    // Both still arrive at the gain where the band sits.
    EXPECT_NEAR(response_db(peaking(1_kHz, 4.0, 12.0), stereo, 1_kHz), 12.0, 0.3);
}

/// One pair of numbers per channel, so what is in one channel stays there.
TEST(Biquad, KeepsEachChannelApart)
{
    Biquad filter;
    filter.configure(peaking(1_kHz, 1.0, 12.0), stereo.num_channels);

    constexpr std::size_t num_frames{256};
    std::vector<float> block(stereo.samples_per(Frames{num_frames}), 0.0F);

    // The left channel alone carries anything.
    for (std::size_t frame = 0; frame < num_frames; ++frame)
        block[frame * stereo.num_channels] = 0.5F;

    filter.process(block);

    for (std::size_t frame = 0; frame < num_frames; ++frame)
        ASSERT_FLOAT_EQ(block[(frame * stereo.num_channels) + 1], 0.0F) << "frame " << frame;
}

/// A block boundary is not something the sound crosses: what is carried says so.
TEST(Biquad, CarriesWhatItHoldsAcrossCalls)
{
    constexpr std::size_t num_frames{512};

    std::vector<float> whole(stereo.samples_per(Frames{num_frames}));
    write_tone(whole, stereo, 1_kHz, 0);

    std::vector<float> halves{whole};

    Biquad one;
    one.configure(peaking(1_kHz, 1.0, 9.0), stereo.num_channels);
    one.process(whole);

    Biquad two;
    two.configure(peaking(1_kHz, 1.0, 9.0), stereo.num_channels);

    const std::size_t half{halves.size() / 2};
    two.process(std::span{halves}.first(half));
    two.process(std::span{halves}.subspan(half));

    EXPECT_EQ(whole, halves);
}

/// Forgotten rather than carried: what was held belonged to a stream that has ended.
TEST(Biquad, ForgetsWhatItHeldWhenConfiguredAgain)
{
    constexpr std::size_t num_frames{256};

    std::vector<float> first(stereo.samples_per(Frames{num_frames}));
    write_tone(first, stereo, 1_kHz, 0);

    std::vector<float> again{first};

    Biquad filter;
    filter.configure(peaking(1_kHz, 1.0, 9.0), stereo.num_channels);
    filter.process(first);

    // Run something through it, then start over: the second run must match the first.
    filter.process(again);
    filter.configure(peaking(1_kHz, 1.0, 9.0), stereo.num_channels);

    write_tone(again, stereo, 1_kHz, 0);
    filter.process(again);

    EXPECT_EQ(first, again);
}

TEST(Biquad, DoesNothingForAFormatItCannotUse)
{
    const StreamSpec nothing{.sample_rate = Frequency{}, .num_channels = 2};
    const BiquadCoefficients flat{};

    const BiquadCoefficients no_rate{BiquadCoefficients::peaking(nothing, 1_kHz, 1.0, 12.0)};
    const BiquadCoefficients no_quality{BiquadCoefficients::peaking(stereo, 1_kHz, 0.0, 12.0)};

    EXPECT_FLOAT_EQ(no_rate.b0, flat.b0);
    EXPECT_FLOAT_EQ(no_rate.b1, flat.b1);
    EXPECT_FLOAT_EQ(no_rate.b2, flat.b2);
    EXPECT_FLOAT_EQ(no_rate.a1, flat.a1);
    EXPECT_FLOAT_EQ(no_rate.a2, flat.a2);

    EXPECT_FLOAT_EQ(no_quality.b0, flat.b0);
    EXPECT_FLOAT_EQ(no_quality.a2, flat.a2);
}

/// A gain moved while a track plays keeps what is carried, so the sound changes without a click.
TEST(Biquad, KeepsWhatItCarriesWhenRetuned)
{
    constexpr std::size_t num_frames{256};

    std::vector<float> block(stereo.samples_per(Frames{num_frames}));
    write_tone(block, stereo, 1_kHz, 0);

    Biquad filter;
    filter.configure(peaking(1_kHz, 1.0, 0.0), stereo.num_channels);
    filter.process(block);

    const float last{block.back()};

    write_tone(block, stereo, 1_kHz, num_frames);
    filter.retune(peaking(1_kHz, 1.0, 6.0));
    filter.process(block);

    // Nothing jumps: the first sample after the change is not far from the last before it.
    EXPECT_LT(std::abs(block.front() - last), 1.0F);
}

TEST(ParametricFilters, MatchRenderedResponsesForEveryKind)
{
    using wiola::audio::EqualizerBand;
    using wiola::audio::FilterKind;

    for (const auto kind : {FilterKind::bell, FilterKind::low_shelf, FilterKind::high_shelf,
             FilterKind::high_pass, FilterKind::low_pass, FilterKind::notch}) {
        for (const Frequency rate : {8_kHz, 44100_Hz, 96_kHz}) {
            const StreamSpec spec{.sample_rate = rate, .num_channels = 2};
            const EqualizerBand band{.id = {1},
                .kind = kind,
                .frequency = 1_kHz,
                .gain_db = 6.0F,
                .quality = 0.7071067811865476};
            const auto coefficients = BiquadCoefficients::design(spec, band);

            for (const Frequency tone : {100_Hz, 500_Hz, 2_kHz, 3_kHz}) {
                const auto predicted = coefficients.response_db(spec, tone);

                ASSERT_TRUE(predicted);
                EXPECT_NEAR(*predicted, response_db(coefficients, spec, tone), 0.1)
                    << "kind=" << static_cast<int>(kind) << " rate=" << rate.hz()
                    << " tone=" << tone.hz();
            }
        }
    }
}

TEST(ParametricFilters, HaveTheSpecifiedPassbandEndpointsAndButterworthCutoff)
{
    using wiola::audio::EqualizerBand;
    using wiola::audio::FilterKind;

    const auto response = [&](FilterKind kind, Frequency frequency) {
        return BiquadCoefficients::design(stereo,
            {.id = {1},
                .kind = kind,
                .frequency = 1_kHz,
                .gain_db = 6.0F,
                .quality = std::sqrt(0.5)})
            .response_db(stereo, frequency);
    };

    EXPECT_NEAR(*response(FilterKind::low_shelf, 0_Hz), 6.0, 1e-8);
    EXPECT_NEAR(*response(FilterKind::low_shelf, 24_kHz), 0.0, 1e-8);
    EXPECT_NEAR(*response(FilterKind::high_shelf, 0_Hz), 0.0, 1e-8);
    EXPECT_NEAR(*response(FilterKind::high_shelf, 24_kHz), 6.0, 1e-8);
    EXPECT_NEAR(*response(FilterKind::low_pass, 1_kHz), -3.0102999566, 1e-8);
    EXPECT_NEAR(*response(FilterKind::high_pass, 1_kHz), -3.0102999566, 1e-8);
    EXPECT_LT(*response(FilterKind::notch, 1_kHz), -200.0);
}

TEST(ParametricFilters, AnalyticSectionMaximaCoverDenseFrequencyMeasurements)
{
    using wiola::audio::FilterKind;

    for (const auto kind : {FilterKind::bell, FilterKind::low_shelf, FilterKind::high_shelf,
             FilterKind::high_pass, FilterKind::low_pass, FilterKind::notch}) {
        for (const double quality : {0.1, std::sqrt(0.5), 1.0, 20.0}) {
            for (const float gain : {-12.0F, 0.0F, 12.0F}) {
                const auto coefficients = BiquadCoefficients::design(stereo,
                    {.id = {1},
                        .kind = kind,
                        .frequency = 1_kHz,
                        .gain_db = gain,
                        .quality = quality});
                const auto peak = coefficients.peak_db();
                ASSERT_TRUE(peak);

                for (int step = 0; step <= 1024; ++step) {
                    const auto response =
                        coefficients.response_db(stereo, Frequency{24000.0 * step / 1024.0});
                    ASSERT_TRUE(response);
                    EXPECT_LE(*response, *peak + 1e-5)
                        << "kind=" << static_cast<int>(kind) << " Q=" << quality << " gain=" << gain
                        << " frequency=" << 24000.0 * step / 1024.0;
                }
            }
        }
    }
}

TEST(ParametricFilters, RejectNonFinitePeakCoefficientsAndUndefinedEndpoints)
{
    BiquadCoefficients invalid;
    invalid.b0 = std::numeric_limits<double>::quiet_NaN();
    EXPECT_FALSE(invalid.peak_db());
    EXPECT_FALSE((BiquadCoefficients{.a1 = -1.0}).peak_db());

    using wiola::audio::FilterKind;
    const auto identity = [&](StreamSpec spec, Frequency frequency, double quality,
                              FilterKind kind = FilterKind::low_pass, float gain = 6.0F) {
        return BiquadCoefficients::design(spec,
            {.id = {1}, .kind = kind, .frequency = frequency, .gain_db = gain, .quality = quality});
    };

    for (const auto spec :
        {StreamSpec{.sample_rate = Frequency{}}, StreamSpec{.sample_rate = Frequency{-1.0}},
            StreamSpec{.sample_rate = Frequency{std::numeric_limits<double>::infinity()}}})
        EXPECT_DOUBLE_EQ(identity(spec, 1_kHz, 1.0).b0, 1.0);

    for (const Frequency frequency :
        {0_Hz, 24_kHz, Frequency{std::numeric_limits<double>::quiet_NaN()}})
        EXPECT_DOUBLE_EQ(identity(stereo, frequency, 1.0).b0, 1.0);

    for (const double quality : {0.0, std::numeric_limits<double>::infinity()})
        EXPECT_DOUBLE_EQ(identity(stereo, 1_kHz, quality).b0, 1.0);

    EXPECT_DOUBLE_EQ(identity(stereo, 1_kHz, 1.0, static_cast<FilterKind>(999)).b0, 1.0);
    EXPECT_DOUBLE_EQ(identity(stereo, 1_kHz, 1.0, FilterKind::high_shelf, 0.0F).b0, 1.0);
}

TEST(ParametricFilters, FindsAnInteriorPeakWhenTheDerivativeIsLinear)
{
    const BiquadCoefficients difference{.b0 = 1.0, .b2 = -1.0};
    const auto peak = difference.peak_db();

    ASSERT_TRUE(peak);
    EXPECT_NEAR(*peak, 20.0 * std::log10(2.0), 1e-12);
}

TEST(BiquadResponse, IntervalMaximumIncludesOnlyStationaryPointsInsideItsDomain)
{
    const auto coefficients = BiquadCoefficients::peaking(stereo, 1_kHz, 10.0, 12.0);
    const auto peak = coefficients.peak_db(stereo, 500_Hz, 2_kHz);
    ASSERT_TRUE(peak);
    EXPECT_NEAR(*peak, 12.0, 1e-8);

    for (const auto interval : {
             std::pair{0_Hz,  500_Hz},
             std::pair{2_kHz, 24_kHz}
    }) {
        const auto maximum = coefficients.peak_db(stereo, interval.first, interval.second);
        ASSERT_TRUE(maximum);
        EXPECT_LT(*maximum, 1.0);
        for (int step = 0; step <= 1000; ++step) {
            const Frequency frequency{interval.first.hz() +
                (interval.second.hz() - interval.first.hz()) * (step / 1000.0)};
            EXPECT_LE(*coefficients.response_db(stereo, frequency), *maximum + 1e-8);
        }
    }
    EXPECT_FALSE(coefficients.peak_db(stereo, 2_kHz, 1_kHz));
    EXPECT_FALSE(coefficients.peak_db(stereo, Frequency{-1.0}, 1_kHz));
    EXPECT_FALSE(coefficients.peak_db(stereo, 0_Hz, 25_kHz));
    EXPECT_FALSE(coefficients.peak_db(stereo, Frequency{NAN}, 1_kHz));
    EXPECT_FALSE(coefficients.peak_db({.sample_rate = 0_Hz}, 0_Hz, 1_kHz));
    EXPECT_DOUBLE_EQ(*coefficients.peak_db(stereo, 1_kHz, 1_kHz),
        *coefficients.response_db(stereo, 1_kHz));
}

TEST(Biquad, NonFiniteInputDoesNotPoisonHistoryOrTheOtherChannel)
{
    for (const float invalid : {std::numeric_limits<float>::quiet_NaN(),
             std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity()}) {
        Biquad actual, reference;
        actual.configure(peaking(100_Hz, 20.0, 12.0), stereo.num_channels);
        reference.configure(peaking(100_Hz, 20.0, 12.0), stereo.num_channels);

        std::array<float, 8> input{0.25F, -0.125F, 0.125F, 0.25F, -0.25F, 0.125F, 0.0F, 0.0F};
        auto expected = input;

        actual.process(input);
        reference.process(expected);

        input = {invalid, 0.25F, 0.125F, -0.25F, 0.25F, -0.125F, 0.0F, 0.125F};
        expected = input;
        expected[0] = 0.0F;

        actual.process(input);
        reference.process(expected);

        EXPECT_EQ(input, expected);

        for (int block = 0; block < 16; ++block) {
            input.fill(0.125F);
            expected = input;

            actual.process(input);
            reference.process(expected);

            EXPECT_EQ(input, expected);
        }
    }
}

TEST(Biquad, InheritedHistoryMatchesTheRetunedTimeDomainRecurrence)
{
    Biquad original, updated;
    original.configure(peaking(100_Hz, 20.0, 12.0), stereo.num_channels);
    const auto coefficients = peaking(100_Hz, 20.0, 11.9);
    updated.configure(coefficients, stereo.num_channels);
    std::array<double, 8> input{0.25, -0.125, 0.125, 0.25, -0.25, 0.125, 0.0, 0.25};
    auto output = input;
    original.process(output);

    updated.inherit_history(original, 0.5);
    std::array<double, 2> next{0.125, -0.25};
    auto expected = next;

    for (std::size_t channel = 0; channel < 2; ++channel)
        expected[channel] = coefficients.b0 * next[channel] +
            0.5 *
                (coefficients.b1 * input[6 + channel] + coefficients.b2 * input[4 + channel] -
                    coefficients.a1 * output[6 + channel] - coefficients.a2 * output[4 + channel]);

    updated.process(next);

    for (std::size_t channel = 0; channel < 2; ++channel)
        EXPECT_NEAR(next[channel], expected[channel], 1e-15);
}

TEST(Biquad, InsertionUsesTheUpstreamSignalAsItsPreviousIdentityOutput)
{
    Biquad upstream, inserted;
    upstream.configure({}, stereo.num_channels);
    const auto coefficients = peaking(100_Hz, 20.0, 12.0);
    inserted.configure(coefficients, stereo.num_channels);
    std::array<double, 4> past{0.125, -0.25, 0.25, -0.125};
    upstream.process(past);

    inserted.inherit_output(upstream, 0.5);
    std::array<double, 2> next{0.125, -0.25};
    auto expected = next;

    for (std::size_t channel = 0; channel < 2; ++channel)
        expected[channel] = coefficients.b0 * next[channel] +
            0.5 *
                ((coefficients.b1 - coefficients.a1) * past[2 + channel] +
                    (coefficients.b2 - coefficients.a2) * past[channel]);

    inserted.process(next);

    for (std::size_t channel = 0; channel < 2; ++channel)
        EXPECT_NEAR(next[channel], expected[channel], 1e-15);
}

TEST(Biquad, UnpreparedIdentityObservationRetainsNoSignalAcrossConfiguration)
{
    Biquad filter;
    const std::array<double, 4> past{0.25, -0.5, 0.125, -0.25};
    filter.observe_identity(past);
    filter.configure(peaking(100_Hz, 20.0, 12.0), stereo.num_channels);
    std::array<double, 4> silence{};

    filter.process(silence);

    EXPECT_EQ(silence, (std::array<double, 4>{}));
}

TEST(Biquad, IncompatibleChannelHistoryResetsRatherThanCrossingChannelShapes)
{
    for (const bool output_only : {false, true}) {
        Biquad mono, target;
        mono.configure({}, 1);
        target.configure(peaking(100_Hz, 20.0, 12.0), stereo.num_channels);
        std::array<double, 4> signal{0.25, -0.5, 0.125, -0.25};
        target.process(signal);

        if (output_only)
            target.inherit_output(mono, 1.0);
        else
            target.inherit_history(mono, 1.0);
        std::array<double, 4> silence{};
        target.process(silence);

        EXPECT_EQ(silence, (std::array<double, 4>{}));
    }
}

TEST(Biquad, SelectedChannelProcessingLeavesOtherChannelsAndIncompleteFramesUntouched)
{
    Biquad filter;
    filter.configure(peaking(100_Hz, 1.0, 6.0), 2);
    std::array<double, 5> samples{0.25, 0.5, 0.125, -0.25, 0.75};
    const auto original = samples;
    filter.process_channel(samples, 2);
    EXPECT_EQ(samples, original);

    filter.process_channel(samples, 0);
    EXPECT_NE(samples[0], original[0]);
    EXPECT_EQ(samples[1], original[1]);
    EXPECT_EQ(samples[3], original[3]);
    EXPECT_EQ(samples[4], original[4]);
}
