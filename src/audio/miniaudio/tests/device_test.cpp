/**
 * @file
 * @brief Unit tests for the miniaudio playback device.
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

#include <fakes/tone.hpp>
#include <wiola/audio/miniaudio/device.hpp>
#include <wiola/audio/source.hpp>
#include <wiola/media/stream_spec.hpp>
#include <wiola/units.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <limits>
#include <span>
#include <stdexcept>
#include <thread>
#include <utility>

namespace {

using wiola::audio::Device;
using wiola::audio::DeviceState;
using wiola::testing::SineSource;
using namespace wiola::units;
using wiola::audio::Source;
using wiola::pcm::StreamSpec;

constexpr StreamSpec stereo{.sample_rate = 48_kHz, .num_channels = 2};

/// Answers with silence and remembers what it was asked for, filling `fill_fraction` of every span.
class CountingSource final : public Source {
public:
    CountingSource(StreamSpec spec, double fill_fraction) noexcept
        : spec_{spec}
        , fill_fraction_{fill_fraction}
    {
    }

    std::size_t render(std::span<float> interleaved) noexcept override
    {
        const wiola::pcm::Frames num_frames{static_cast<std::size_t>(
            static_cast<double>(spec_.frames_per(interleaved.size()).count()) * fill_fraction_
        )};
        const std::size_t num_rendered{spec_.samples_per(num_frames)};

        std::ranges::fill(interleaved, 0.0F);
        num_asked_.fetch_add(interleaved.size(), std::memory_order_relaxed);

        return num_rendered;
    }

    [[nodiscard]] StreamSpec spec() const noexcept override { return spec_; }

    [[nodiscard]] std::size_t num_asked() const noexcept
    {
        return num_asked_.load(std::memory_order_relaxed);
    }

private:
    StreamSpec spec_;
    double fill_fraction_;
    std::atomic<std::size_t> num_asked_{0};
};

TEST(Device, ReportsItsSpecBeforeStarting)
{
    SineSource tone{stereo, 440_Hz};
    auto device = wiola::core::Lease<Device>::make(tone);

    EXPECT_EQ(device->spec(), stereo);
    EXPECT_EQ(device->state(), DeviceState::closed);
    EXPECT_FALSE(device->running());
    EXPECT_EQ(device->num_padded_callbacks(), 0u);
}

/// Stopping gives back the callback, not the output, so starting again does not reopen anything.
TEST(Device, KeepsTheOutputBetweenStops)
{
    SineSource tone{stereo, 440_Hz};
    auto device = wiola::core::Lease<Device>::make(tone);
    auto control{wiola::audio::Output::acquire(device)};

    if (!control.start())
        GTEST_SKIP() << "no playback device on this machine";

    EXPECT_EQ(device->state(), DeviceState::running);

    control.stop();
    EXPECT_EQ(device->state(), DeviceState::stopped);

    ASSERT_TRUE(control.start());
    EXPECT_EQ(device->state(), DeviceState::running);

    control.stop();
    control.stop();
    EXPECT_EQ(device->state(), DeviceState::stopped);
}

TEST(Device, AsksItsSourceForFramesWhileRunning)
{
    CountingSource source{stereo, 1.0};
    auto device = wiola::core::Lease<Device>::make(source);
    auto control{wiola::audio::Output::acquire(device)};

    if (!control.start())
        GTEST_SKIP() << "no playback device on this machine";

    EXPECT_TRUE(device->running());

    std::this_thread::sleep_for(std::chrono::milliseconds{120});
    control.stop();

    EXPECT_FALSE(device->running());
    EXPECT_GT(source.num_asked(), 0u);
    EXPECT_GT(device->progress().rendered, wiola::pcm::Frames{});
    EXPECT_EQ(device->num_padded_callbacks(), 0u);
}

TEST(Device, CountsACallbackTheSourceCouldNotFill)
{
    CountingSource source{stereo, 0.5};
    auto device = wiola::core::Lease<Device>::make(source);
    auto control{wiola::audio::Output::acquire(device)};

    if (!control.start())
        GTEST_SKIP() << "no playback device on this machine";

    std::this_thread::sleep_for(std::chrono::milliseconds{120});
    control.stop();

    EXPECT_GT(device->num_padded_callbacks(), 0u);
    EXPECT_LT(device->progress().rendered, stereo.frames_per(source.num_asked()));
}

TEST(Device, DeclaredSpeakerLayoutsRetainTheirFormatAcrossAnOpenAttempt)
{
    using wiola::pcm::ChannelLayout;
    for (const auto spec : {
             StreamSpec{.sample_rate = 48_kHz,
                        .num_channels = 1,
                        .channel_layout = ChannelLayout::mono               },
             StreamSpec{.sample_rate = 48_kHz,
                        .num_channels = 2,
                        .channel_layout = ChannelLayout::stereo             },
             StreamSpec{.sample_rate = 48_kHz,
                        .num_channels = 6,
                        .channel_layout = ChannelLayout::five_point_one_side},
             StreamSpec{.sample_rate = 48_kHz,
                        .num_channels = 6,
                        .channel_layout = ChannelLayout::five_point_one_back}
    }) {
        SCOPED_TRACE(static_cast<int>(spec.channel_layout));
        CountingSource silence{spec, 1};
        const auto device = wiola::core::Lease<Device>::make(silence);
        auto connection = wiola::audio::Output::acquire(device);
        const bool opened = connection.start();

        EXPECT_EQ(device->spec(), spec);
        EXPECT_EQ(device->running(), opened);
        connection.stop();
        EXPECT_FALSE(device->running());
        EXPECT_EQ(device->spec(), spec);
    }
}

} // namespace

TEST(Device, StoppedPermissionResetsSourceHistoryWithoutOpeningHardware)
{
    class ResetSource final : public wiola::audio::Source {
    public:
        std::size_t render(std::span<float>) noexcept override { return 0; }

        wiola::pcm::StreamSpec spec() const noexcept override { return stereo; }

        void reset() noexcept override { ++resets; }

        unsigned resets{};
    };

    ResetSource source;
    const auto device = wiola::core::Lease<wiola::audio::Device>::make(source);
    auto stopped = wiola::audio::Output::quiesce(device);
    ASSERT_TRUE(stopped);
    EXPECT_TRUE(stopped->reset_stream());
    EXPECT_EQ(source.resets, 1U);
    EXPECT_EQ(device->state(), wiola::audio::DeviceState::closed);
    EXPECT_EQ(device->progress().rendered, wiola::pcm::Frames{});
}

TEST(Device, WarmResetKeepsTheNegotiatedDeviceAndMonotonicMaterialCount)
{
    SineSource source{stereo, 440_Hz};
    const auto device = wiola::core::Lease<Device>::make(source);
    auto control = wiola::audio::Output::acquire(device);
    if (!control.start())
        GTEST_SKIP() << "No audio backend is available";

    auto stopped = wiola::audio::Output::quiesce(std::move(control));
    ASSERT_TRUE(stopped);
    const auto rendered = device->progress().rendered;
    EXPECT_TRUE(stopped->reset_stream());
    EXPECT_EQ(device->state(), DeviceState::stopped);
    EXPECT_EQ(device->progress().rendered, rendered);
    stopped.reset();

    control = wiola::audio::Output::acquire(device);
    EXPECT_TRUE(control.start());
    control.stop();
}

TEST(Device, RejectsUnrepresentableSourceClocksBeforeOpeningHardware)
{
    class DeclaredSource final : public wiola::audio::Source {
    public:
        explicit DeclaredSource(StreamSpec spec)
            : spec_{spec}
        {
        }

        std::size_t render(std::span<float>) noexcept override { return 0; }

        StreamSpec spec() const noexcept override { return spec_; }

    private:
        const StreamSpec spec_;
    };

    for (const double rate : {0.0, 0.5, stereo.sample_rate.hz() + 0.5,
             std::numeric_limits<double>::max(), std::numeric_limits<double>::quiet_NaN()}) {
        DeclaredSource source{
            StreamSpec{wiola::units::Frequency{rate}, 2}
        };
        EXPECT_THROW((Device{source}), std::invalid_argument);
    }

    DeclaredSource too_many{
        StreamSpec{stereo.sample_rate, std::numeric_limits<std::size_t>::max()}
    };
    EXPECT_THROW((Device{too_many}), std::invalid_argument);
    DeclaredSource empty{
        StreamSpec{stereo.sample_rate, 0}
    };
    EXPECT_THROW((Device{empty}), std::invalid_argument);
}
