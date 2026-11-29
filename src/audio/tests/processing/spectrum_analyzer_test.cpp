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

#include <wiola/audio/spectrum_analyzer.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <complex>
#include <limits>
#include <numbers>
#include <stdexcept>

namespace {

using namespace wiola::audio;
using namespace wiola::units;

TEST(SpectrumAnalyzer, RejectsInvalidPlansAndStreamWindows)
{
    for (const std::size_t size : {0, 4, 9, 131072})
        EXPECT_THROW(SpectrumAnalyzer{size}, std::invalid_argument);

    SpectrumAnalyzer analyzer{8};
    std::array<float, 8> input{};
    EXPECT_THROW(static_cast<void>(analyzer.analyze({}, input)), std::invalid_argument);
    EXPECT_THROW(static_cast<void>(analyzer.analyze({.sample_rate = Frequency{}, .num_channels = 1},
                     input)),
        std::invalid_argument);
    EXPECT_THROW(static_cast<void>(analyzer.analyze({.num_channels = 0}, input)),
        std::invalid_argument);
}

TEST(SpectrumAnalyzer, MatchesAnIndependentDirectTransformOfKnownWindowWeights)
{
    SpectrumAnalyzer analyzer{8};
    constexpr std::array<float, 8> input{0.2F, -0.3F, 0.7F, 0.5F, -0.1F, 0.9F, -0.4F, 0.1F};
    const double low = (2.0 - std::sqrt(2.0)) / 4.0;
    const double high = (2.0 + std::sqrt(2.0)) / 4.0;
    const std::array weights{0.0, low, 0.5, high, 1.0, high, 0.5, low};
    const auto result = analyzer.analyze({.sample_rate = 8_Hz, .num_channels = 1}, input);

    ASSERT_EQ(result.bins.size(), 5U);

    for (std::size_t bin = 0; bin < result.bins.size(); ++bin) {
        std::complex<double> expected{};

        for (std::size_t index = 0; index < input.size(); ++index)
            expected += static_cast<double>(input[index]) * weights[index] *
                std::polar(1.0, -2.0 * std::numbers::pi * bin * index / input.size());

        const double scale = (bin == 0 || bin == 4 ? 1.0 : 2.0) / 4.0;
        EXPECT_NEAR(result.bins[bin].power, std::norm(expected) * scale * scale, 1e-14);
        EXPECT_DOUBLE_EQ(result.bins[bin].frequency.hz(), bin);
    }
}

TEST(SpectrumAnalyzer, CalibratesFullScaleDcNyquistAndBinCenteredSines)
{
    constexpr std::size_t frames{1024};
    SpectrumAnalyzer analyzer{frames};
    std::array<float, frames> samples{};
    const wiola::pcm::StreamSpec spec{.sample_rate = 48_kHz, .num_channels = 1};

    samples.fill(1.0F);
    EXPECT_NEAR(analyzer.analyze(spec, samples).bins[0].dbfs(), 0.0, 1e-10);

    for (std::size_t index = 0; index < frames; ++index)
        samples[index] = index % 2 ? -1.0F : 1.0F;

    EXPECT_NEAR(analyzer.analyze(spec, samples).bins[frames / 2].dbfs(), 0.0, 1e-10);

    for (std::size_t index = 0; index < frames; ++index)
        samples[index] =
            static_cast<float>(0.5 * std::sin(2.0 * std::numbers::pi * 64 * index / frames));

    const auto spectrum = analyzer.analyze(spec, samples);
    EXPECT_NEAR(spectrum.bins[64].dbfs(), 20.0 * std::log10(0.5), 1e-6);
    EXPECT_LT(spectrum.bins[256].dbfs(), -110.0);
}

TEST(SpectrumAnalyzer, AggregatesChannelPowersWithoutCancellingAntiphaseStereo)
{
    constexpr std::size_t frames{1024};
    SpectrumAnalyzer analyzer{frames};
    std::array<float, frames * 2> samples{};

    for (std::size_t index = 0; index < frames; ++index) {
        const auto value =
            static_cast<float>(std::sin(2.0 * std::numbers::pi * 32 * index / frames));
        samples[index * 2] = value;
        samples[index * 2 + 1] = -value;
    }

    const auto result = analyzer.analyze({.sample_rate = 44100_Hz, .num_channels = 2}, samples);
    EXPECT_NEAR(result.bins[32].dbfs(), 0.0, 1e-6);

    for (std::size_t index = 0; index < frames; ++index)
        samples[index * 2 + 1] = 0.0F;

    EXPECT_NEAR(analyzer.analyze({.num_channels = 2}, samples).bins[32].dbfs(), -3.0102999566,
        1e-6);
}

TEST(SpectrumAnalyzer, SilenceAndNonFiniteSamplesRemainFiniteAndReportSanitization)
{
    SpectrumAnalyzer analyzer{8};
    std::array<float, 8> samples{};
    samples[1] = std::numeric_limits<float>::quiet_NaN();
    samples[2] = std::numeric_limits<float>::infinity();
    const auto result = analyzer.analyze({.num_channels = 1}, samples);

    EXPECT_EQ(result.invalid_samples, 2U);

    for (const auto& bin : result.bins)
        EXPECT_DOUBLE_EQ(bin.dbfs(), -120.0);

    EXPECT_DOUBLE_EQ((SpectrumBin{.power = -1.0}).dbfs(-90.0), -90.0);
    EXPECT_DOUBLE_EQ((SpectrumBin{.power = std::numeric_limits<double>::infinity()}).dbfs(),
        -120.0);
}

} // namespace
