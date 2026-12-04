/**
 * @file
 * @brief The equalizer as the window drives it.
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
#include <wiola/app/playback/comparison_monitor.hpp>

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cmath>
#include <numbers>
#include <thread>

namespace {

using namespace wiola;
using namespace units;

TEST(ComparisonMonitor, MeasuresBothCurvesOnTheSameSourceAndInvalidatesEditsAndSeeks)
{
    const pcm::StreamSpec spec{.sample_rate = 48_kHz, .num_channels = 2};
    const auto capture = core::Lease<audio::SpectrumCapture>::make();
    audio::Stage::configure(capture, spec);
    app::ComparisonMonitor monitor{capture};
    auto workspace = app::EqualizerWorkspace::from_settings(audio::EqualizerSettings::defaults({}));
    workspace.match_loudness = true;
    auto louder = std::make_shared<audio::EqualizerProgram>();
    louder->tones.warmth = 6;
    for (auto& mode : workspace.modes)
        mode.versions[1] = louder;
    monitor.configure(workspace);
    EXPECT_FALSE(monitor.levels().ready);

    std::array<float, audio::SpectrumFeed::hop_frames * 2> samples{};
    for (std::size_t block = 0; block < 90; ++block) {
        for (std::size_t frame = 0; frame < samples.size() / 2; ++frame) {
            const auto time = double(block * audio::SpectrumFeed::hop_frames + frame) / 48000;
            const auto value = static_cast<float>(.1 * std::sin(2 * std::numbers::pi * 350 * time));
            samples[frame * 2] = samples[frame * 2 + 1] = value;
        }
        capture->process(samples);
        std::this_thread::sleep_for(std::chrono::milliseconds{25});
    }
    auto levels = monitor.levels();
    ASSERT_TRUE(levels.ready);
    EXPECT_NEAR(levels.gains[0], 1, .001);
    EXPECT_NEAR(20 * std::log10(levels.gains[1]), -6, .05);

    // Selecting B alone keeps both measured curves valid.
    workspace.modes[1].active = 1;
    monitor.configure(workspace);
    EXPECT_TRUE(monitor.levels().ready);
    capture->reset();
    EXPECT_FALSE(monitor.levels().ready);
    workspace.match_loudness = false;
    monitor.configure(workspace);
    EXPECT_FALSE(monitor.levels().ready);
    EXPECT_EQ(monitor.levels().gains, (std::array<float, 2>{1, 1}));
}

TEST(ComparisonMonitor, IdenticalProgramsAndShutdownNeedNoAnalysis)
{
    const auto capture = core::Lease<audio::SpectrumCapture>::make();
    app::ComparisonMonitor monitor{capture};
    auto workspace = app::EqualizerWorkspace::from_settings(audio::EqualizerSettings::defaults({}));
    workspace.match_loudness = true;
    monitor.configure(workspace);
    EXPECT_FALSE(monitor.levels().ready);
    monitor.stop();
    monitor.stop();
    EXPECT_FALSE(monitor.levels().unavailable);
}

} // namespace

TEST(ComparisonMonitor, UnsupportedStreamsDoNotPoisonTheNextTrack)
{
    const auto capture = core::Lease<audio::SpectrumCapture>::make();
    audio::Stage::configure(capture, {.sample_rate = 4_kHz, .num_channels = 1});
    app::ComparisonMonitor monitor{capture};
    auto workspace = app::EqualizerWorkspace::from_settings(audio::EqualizerSettings::defaults({}));
    workspace.match_loudness = true;
    auto edited = std::make_shared<audio::EqualizerProgram>();
    edited->tones.bass = 1;
    for (auto& mode : workspace.modes)
        mode.versions[1] = edited;
    monitor.configure(workspace);
    std::vector<float> pcm(audio::SpectrumFeed::window_frames, .1F);
    capture->process(pcm);
    const auto wait_for = [](auto predicate) {
        const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds{3};
        while (!predicate() && std::chrono::steady_clock::now() < limit)
            std::this_thread::sleep_for(std::chrono::milliseconds{2});
        return predicate();
    };
    ASSERT_TRUE(wait_for([&] { return monitor.levels().unavailable; }));
    audio::Stage::configure(capture, {.sample_rate = 48_kHz, .num_channels = 1});
    capture->process(pcm);
    EXPECT_TRUE(wait_for([&] { return !monitor.levels().unavailable; }));
    EXPECT_FALSE(monitor.levels().ready);
}

TEST(ComparisonMonitor, InvalidWorkspaceIsRejectedWithoutDereferencingEmptyVersions)
{
    const auto capture = core::Lease<audio::SpectrumCapture>::make();
    app::ComparisonMonitor monitor{capture};
    monitor.configure({});
    EXPECT_TRUE(monitor.levels().unavailable);
    monitor.configure(
        app::EqualizerWorkspace::from_settings(audio::EqualizerSettings::defaults({}))
    );
    EXPECT_FALSE(monitor.levels().unavailable);
}

#if WIOLA_TEST_ALLOCATOR_REPLACEMENT
TEST(ComparisonMonitor, StartupAllocationFailuresNeverLeaveAnUnconsumedCaptureSubscription)
{
    auto workspace = app::EqualizerWorkspace::from_settings(audio::EqualizerSettings::defaults({}));
    workspace.match_loudness = true;
    auto alternate = std::make_shared<audio::EqualizerProgram>();
    alternate->tones.warmth = 3;
    for (auto& mode : workspace.modes)
        mode.versions[1] = alternate;

    bool startup_failure{}, recovered{};
    constexpr std::size_t allocation_search_limit{64};
    for (std::size_t allocation = 0; allocation < allocation_search_limit; ++allocation) {
        const auto capture = core::Lease<audio::SpectrumCapture>::make();
        audio::Stage::configure(capture, {.sample_rate = 48_kHz, .num_channels = 1});
        app::ComparisonMonitor monitor{capture};
        bool allocation_threw{};
        try {
            wiola::testing::AllocationFailure fail{allocation,
                wiola::testing::AllocationFailure::Mode::once};
            monitor.configure(workspace);
        } catch (const std::bad_alloc&) {
            allocation_threw = true;
        }

        if (!allocation_threw && !monitor.levels().unavailable) {
            recovered = true;
            monitor.stop();
            break;
        }
        startup_failure = startup_failure || !allocation_threw;
        std::vector<float> samples(audio::SpectrumFeed::window_frames, .1F);
        capture->process(samples);
        audio::SpectrumWindow window;
        EXPECT_FALSE(capture->feed()->take_latest(window));
        monitor.configure(workspace);
        EXPECT_FALSE(monitor.levels().unavailable);
        monitor.stop();
    }
    EXPECT_TRUE(startup_failure);
    EXPECT_TRUE(recovered);
}
#endif
