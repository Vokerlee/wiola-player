/**
 * @file
 * @brief Unit tests for the shaped source.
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

#include <buffering/shaped_source.hpp>
#include <fixtures/shaping.hpp>
#include <wiola/audio/processing_chain.hpp>
#include <wiola/audio/source.hpp>
#include <wiola/media/stream_spec.hpp>
#include <wiola/units.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>

namespace {

using wiola::audio::ProcessingChain;
using namespace wiola::units;
using wiola::audio::Source;
using wiola::engine::ShapedSource;
using wiola::pcm::StreamSpec;

constexpr StreamSpec stereo{.sample_rate = 48_kHz, .num_channels = 2};
constexpr StreamSpec mono{.sample_rate = 44100_Hz, .num_channels = 1};

/// Fills what it gives with `value`, and gives at most `num_samples` of it.
class FixedSource final : public Source {
public:
    FixedSource(StreamSpec spec, float value, std::size_t num_samples) noexcept
        : spec_{spec}
        , value_{value}
        , num_samples_{num_samples}
    {
    }

    std::size_t render(std::span<float> interleaved) noexcept override
    {
        const std::size_t num_rendered{std::min(num_samples_, interleaved.size())};

        std::ranges::fill(interleaved.first(num_rendered), value_);

        return num_rendered;
    }

    [[nodiscard]] StreamSpec spec() const noexcept override { return spec_; }

private:
    StreamSpec spec_;
    float value_;
    std::size_t num_samples_;
};

/// A downstream implementation, with no ProcessingChain or built-in equalizer dependency.
class SuppliedStage final : public wiola::audio::Stage {
public:
    std::unique_ptr<Preparation> prepare_change(StreamSpec) noexcept override { return nullptr; }

    void process(std::span<float> samples) noexcept override
    {
        ++calls;
        for (auto& sample : samples)
            sample *= 0.5F;
    }

    std::size_t calls{0};
};

TEST(ShapedSource, AppliesAnIndependentlySuppliedStageOnlyToRenderedSamples)
{
    FixedSource inner{stereo, 0.5F, 2};
    SuppliedStage processing;
    ShapedSource source{inner, processing};
    std::array block{1.0F, 1.0F, 1.0F, 1.0F};

    EXPECT_EQ(source.render(block), 2U);
    EXPECT_EQ(block, (std::array{0.25F, 0.25F, 1.0F, 1.0F}));
    EXPECT_EQ(processing.calls, 1U);
    EXPECT_EQ(source.spec(), stereo);
}

TEST(ShapedSource, ReportsTheSpecOfWhatItWraps)
{
    FixedSource inner{mono, 1.0F, 8};
    wiola::testing::Shaping shaping{mono};
    ShapedSource source{inner, shaping.chain.get()};

    EXPECT_EQ(source.spec(), mono);
}

TEST(ShapedSource, LeavesSamplesAloneWhileNothingIsAsked)
{
    FixedSource inner{stereo, 0.5F, 8};
    wiola::testing::Shaping shaping{stereo};
    ShapedSource source{inner, shaping.chain.get()};

    std::array<float, 8> block{};

    EXPECT_EQ(source.render(block), block.size());

    for (const float sample : block)
        EXPECT_FLOAT_EQ(sample, 0.5F);
}

TEST(ShapedSource, AppliesTheProcessingChain)
{
    FixedSource inner{stereo, 0.8F, 8};
    wiola::testing::Shaping shaping{stereo};
    ShapedSource source{inner, shaping.chain.get()};

    shaping.volume->set_gain(0.5F);

    std::array<float, 8> block{};
    source.render(block);

    for (const float sample : block)
        EXPECT_FLOAT_EQ(sample, 0.4F);
}

TEST(ShapedSource, GivesWhatItWasGiven)
{
    FixedSource inner{stereo, 0.5F, 4};
    wiola::testing::Shaping shaping{stereo};
    ShapedSource source{inner, shaping.chain.get()};

    std::array<float, 8> block{};

    EXPECT_EQ(source.render(block), 4U);
}

/// Past what the inner source gave there is nothing to shape, and what is there belongs to
/// whoever asked.
TEST(ShapedSource, ShapesOnlyWhatTheInnerSourceGave)
{
    FixedSource inner{stereo, 0.8F, 4};
    wiola::testing::Shaping shaping{stereo};
    ShapedSource source{inner, shaping.chain.get()};

    shaping.volume->set_gain(0.5F);

    std::array<float, 8> block{};
    block.fill(42.0F);

    ASSERT_EQ(source.render(block), 4U);

    EXPECT_FLOAT_EQ(block[3], 0.4F);
    EXPECT_FLOAT_EQ(block[4], 42.0F);
}

TEST(ShapedSource, TakesTheSettingAsItIsWhenAsked)
{
    FixedSource inner{stereo, 0.8F, 8};
    wiola::testing::Shaping shaping{stereo};
    ShapedSource source{inner, shaping.chain.get()};

    std::array<float, 8> first{};
    std::array<float, 8> second{};

    source.render(first);
    shaping.volume->set_gain(0.0F);
    source.render(second);

    EXPECT_FLOAT_EQ(first[0], 0.8F);
    EXPECT_FLOAT_EQ(second[0], 0.0F);
}

TEST(ShapedSource, AnswersAsASource)
{
    FixedSource inner{stereo, 0.5F, 8};
    wiola::testing::Shaping shaping{stereo};
    ShapedSource shaped{inner, shaping.chain.get()};
    Source& source{shaped};

    std::array<float, 8> block{};

    EXPECT_EQ(source.render(block), block.size());
    EXPECT_EQ(source.spec(), stereo);
}

class OverreportingSource final : public Source {
public:
    std::size_t render(std::span<float> interleaved) noexcept override
    {
        return interleaved.size() + 1;
    }

    [[nodiscard]] StreamSpec spec() const noexcept override { return stereo; }
};

TEST(ShapedSource, RejectsAnImpossibleCountFromTheInnerSource)
{
    OverreportingSource inner;
    ProcessingChain chain;
    ShapedSource source{inner, chain};
    std::array<float, 4> block{};

    EXPECT_EQ(source.render(block), block.size());
}

} // namespace

TEST(ShapedSource, DiscontinuityResetReachesSourceAndProcessing)
{
    class ResetSource final : public Source {
    public:
        std::size_t render(std::span<float>) noexcept override { return 0; }

        StreamSpec spec() const noexcept override { return stereo; }

        void reset() noexcept override { ++resets; }

        unsigned resets{};
    };

    class ResetStage final : public wiola::audio::Stage {
    public:
        void process(std::span<float>) noexcept override { }

        void reset() noexcept override { ++resets; }

        unsigned resets{};

    private:
        std::unique_ptr<Preparation> prepare_change(wiola::pcm::StreamSpec) override
        {
            return nullptr;
        }
    };

    ResetSource inner;
    ResetStage processing;
    ShapedSource shaped{inner, processing};

    shaped.reset();
    EXPECT_EQ(inner.resets, 1U);
    EXPECT_EQ(processing.resets, 1U);
    EXPECT_EQ(shaped.spec(), stereo);
}
