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
#include <wiola/audio/spectrum_capture.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <numeric>
#include <stdexcept>
#include <thread>

namespace {

using namespace wiola::audio;
using namespace wiola::units;
constexpr wiola::pcm::StreamSpec spec{.sample_rate = 48_kHz, .num_channels = 2};

TEST(SpectrumCapture, RemainsTransparentBeforePreparationAndWhileUnsubscribed)
{
    const auto capture = wiola::core::Lease<SpectrumCapture>::make();
    std::array samples{0.25F, -0.5F};
    const auto unchanged = samples;
    capture->process(samples);
    capture->reset();
    EXPECT_EQ(samples, unchanged);
    EXPECT_FALSE(capture->feed());

    wiola::audio::Stage::configure(capture, spec);
    SpectrumWindow window;
    capture->process(samples);
    EXPECT_EQ(samples, unchanged);
    EXPECT_FALSE(capture->feed()->take_latest(window));
    EXPECT_THROW(SpectrumFeed(wiola::pcm::StreamSpec{.num_channels = 0}), std::invalid_argument);
}

TEST(SpectrumCapture, PublishesCompleteChronologicalWindowsAcrossArbitraryChunks)
{
    const auto capture = wiola::core::Lease<SpectrumCapture>::make();
    wiola::audio::Stage::configure(capture, spec);
    capture->set_enabled(true);
    std::vector<float> samples((SpectrumFeed::window_frames + SpectrumFeed::hop_frames) * 2);

    for (std::size_t index = 0; index < samples.size() / 2; ++index) {
        samples[index * 2] = static_cast<float>(index);
        samples[index * 2 + 1] = -static_cast<float>(index);
    }

    const auto unchanged = samples;

    for (std::size_t offset = 0; offset < samples.size();) {
        const auto count = std::min(std::size_t{74}, samples.size() - offset);
        capture->process(std::span{samples}.subspan(offset, count));
        offset += count;
    }

    SpectrumWindow window;
    ASSERT_TRUE(capture->feed()->take_latest(window));
    EXPECT_FALSE(capture->feed()->take_latest(window));
    EXPECT_EQ(samples, unchanged);
    ASSERT_EQ(window.samples.size(), SpectrumFeed::window_frames * 2);
    EXPECT_EQ(window.sequence, 2U);
    EXPECT_EQ(window.spec, spec);

    for (std::size_t index = 0; index < SpectrumFeed::window_frames; ++index) {
        EXPECT_EQ(window.samples[index * 2], index + SpectrumFeed::hop_frames);
        EXPECT_EQ(window.samples[index * 2 + 1],
            -static_cast<float>(index + SpectrumFeed::hop_frames));
    }
}

TEST(SpectrumCapture, DiscontinuitiesSubscriptionsAndStreamChangesInvalidateOldWindows)
{
    const auto capture = wiola::core::Lease<SpectrumCapture>::make();
    wiola::audio::Stage::configure(capture, spec);
    capture->set_enabled(true);
    std::vector<float> samples(SpectrumFeed::window_frames * 2, 0.25F);
    const auto old = capture->feed();
    capture->process(samples);
    const auto epoch = old->epoch();
    capture->reset();
    SpectrumWindow window;
    EXPECT_GT(old->epoch(), epoch);
    EXPECT_FALSE(old->take_latest(window));

    capture->process(samples);
    ASSERT_TRUE(old->take_latest(window));
    const auto previous = window.epoch;
    capture->set_enabled(false);
    capture->process(samples);
    capture->set_enabled(true);
    capture->process(samples);
    ASSERT_TRUE(old->take_latest(window));
    EXPECT_GT(window.epoch, previous);

    const auto prepared =
        wiola::audio::Stage::prepare(capture, {.sample_rate = 44100_Hz, .num_channels = 1});
    EXPECT_EQ(capture->feed(), old);
    ASSERT_TRUE(prepared->commit());
    EXPECT_NE(capture->feed(), old);
    EXPECT_EQ(window.spec, spec);
    EXPECT_FALSE(capture->feed()->take_latest(window));
}

TEST(SpectrumCapture, RestartWithoutAnInterveningCallbackRequiresAnEntireFreshWindow)
{
    const auto capture = wiola::core::Lease<SpectrumCapture>::make();
    wiola::audio::Stage::configure(capture, spec);
    capture->set_enabled(true);
    std::vector<float> old(SpectrumFeed::window_frames * 2, 0.25F);
    capture->process(old);
    const auto feed = capture->feed();
    const auto previous = feed->epoch();

    capture->set_enabled(false);
    capture->set_enabled(true);
    SpectrumWindow window;
    EXPECT_FALSE(feed->take_latest(window));
    EXPECT_GT(feed->epoch(), previous);

    std::vector<float> hop(SpectrumFeed::hop_frames * 2, 0.75F);
    for (std::size_t part = 0; part < 4; ++part) {
        capture->process(hop);
        if (part != 3)
            EXPECT_FALSE(feed->take_latest(window));
    }

    ASSERT_TRUE(feed->take_latest(window));
    EXPECT_GT(window.epoch, previous);
    EXPECT_TRUE(std::ranges::all_of(window.samples, [](float value) { return value == 0.75F; }));

    const auto unchanged = feed->epoch();
    capture->set_enabled(true);
    capture->process(hop);
    EXPECT_TRUE(feed->take_latest(window));
    EXPECT_EQ(feed->epoch(), unchanged);
}

TEST(SpectrumCapture, RenderPublicationAllocatesNothingAndLeavesIncompleteFramesUntouched)
{
    const auto capture = wiola::core::Lease<SpectrumCapture>::make();
    wiola::audio::Stage::configure(capture, spec);
    capture->set_enabled(true);
    std::vector<float> samples(SpectrumFeed::window_frames * 2 + 1, 0.25F);
    const auto unchanged = samples;
    {
#if WIOLA_TEST_ALLOCATOR_REPLACEMENT
        const wiola::testing::AllocationFailure failure{0};
#endif
        capture->process(samples);
        capture->reset();
        capture->process(samples);
    }

    EXPECT_EQ(samples, unchanged);
    SpectrumWindow window;
    EXPECT_TRUE(capture->feed()->take_latest(window));
}

TEST(SpectrumCapture, ConcurrentSlowConsumptionNeverTearsOrBackpressuresTheProducer)
{
    const auto capture = wiola::core::Lease<SpectrumCapture>::make();
    wiola::audio::Stage::configure(capture, spec);
    capture->set_enabled(true);
    const auto feed = capture->feed();
    std::atomic<bool> finished{false};
    std::jthread producer{[&] {
        std::array<float, 512> chunk{};
        std::size_t frame{0};

        for (std::size_t block = 0; block < 1024; ++block) {
            for (std::size_t index = 0; index < chunk.size(); index += 2) {
                chunk[index] = static_cast<float>(frame);
                chunk[index + 1] = -static_cast<float>(frame++);
            }
            capture->process(chunk);
        }
        finished.store(true, std::memory_order_release);
    }};
    SpectrumWindow window;
    std::size_t received{0};

    while (!finished.load(std::memory_order_acquire)) {
        if (!feed->take_latest(window)) {
            std::this_thread::yield();
            continue;
        }
        ++received;
        for (std::size_t frame = 0; frame < SpectrumFeed::window_frames; ++frame) {
            ASSERT_EQ(window.samples[frame * 2], window.samples[0] + frame);
            ASSERT_EQ(window.samples[frame * 2 + 1], -window.samples[frame * 2]);
        }
    }

    producer.join();
    static_cast<void>(feed->take_latest(window));
    EXPECT_GT(window.sequence, 0U);
    EXPECT_GT(received + window.sequence, 0U);
}

} // namespace
