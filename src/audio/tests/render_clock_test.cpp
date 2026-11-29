/**
 * @file
 * @brief Progress semantics, deadline boundaries and callback publication.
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

#include <support/allocation_failure.hpp>
#include <wiola/audio/render_clock.hpp>

#include <gtest/gtest.h>

#include <limits>
#include <semaphore>
#include <thread>

namespace {

using wiola::audio::DrainStatus;
using wiola::audio::OutputProgress;
using wiola::audio::PresentationPosition;
using wiola::audio::RenderClock;
using wiola::audio::TimingAccuracy;
using wiola::pcm::Frames;
using namespace std::chrono_literals;

TEST(OutputProgress, ChoosesPresentationWhenAvailableAndBoundsItToRenderedMaterial)
{
    const OutputProgress unknown{Frames{12}, std::nullopt, DrainStatus::pending};
    EXPECT_EQ(unknown.position(), Frames{12});
    EXPECT_FALSE(unknown.drained());

    const OutputProgress delayed{
        Frames{12},
        PresentationPosition{Frames{4}, TimingAccuracy::measured},
        DrainStatus::pending
    };
    EXPECT_EQ(delayed.position(), Frames{4});
    const OutputProgress ahead{
        Frames{12},
        PresentationPosition{Frames{20}, TimingAccuracy::estimated},
        DrainStatus::estimated
    };
    EXPECT_EQ(ahead.position(), Frames{12});
    EXPECT_TRUE(ahead.drained());

    const auto immediate = OutputProgress::immediate(Frames{7});
    ASSERT_TRUE(immediate.presented);
    EXPECT_EQ(immediate.presented->accuracy, TimingAccuracy::measured);
    EXPECT_EQ(immediate.position(), Frames{7});
    EXPECT_TRUE(immediate.drained());
}

TEST(RenderClock, SilenceDoesNotCreateMaterialOrExtendItsDrainDeadline)
{
    RenderClock clock;
    const RenderClock::TimePoint start{};
    EXPECT_EQ(clock.progress(start).drain, DrainStatus::confirmed);

    clock.record(Frames{8}, start, 10ms);
    EXPECT_EQ(clock.progress(start + 9ms).rendered, Frames{8});
    EXPECT_EQ(clock.progress(start + 9ms).drain, DrainStatus::pending);
    EXPECT_FALSE(clock.progress(start).presented);

    clock.record(Frames{}, start + 9ms, 100ms);
    EXPECT_EQ(clock.progress(start + 10ms).drain, DrainStatus::estimated);
    EXPECT_EQ(clock.progress(start + 10ms).rendered, Frames{8});
}

TEST(RenderClock, NewMaterialExtendsTheDeadlineAndDiscardKeepsTheCounter)
{
    RenderClock clock;
    const RenderClock::TimePoint start{};
    clock.record(Frames{8}, start, 10ms);
    clock.record(Frames{4}, start + 5ms, 10ms);
    EXPECT_EQ(clock.progress(start + 10ms).drain, DrainStatus::pending);
    EXPECT_EQ(clock.progress(start + 15ms).rendered, Frames{12});
    EXPECT_EQ(clock.progress(start + 15ms).drain, DrainStatus::estimated);

    clock.discard();
    EXPECT_EQ(clock.progress(start).rendered, Frames{12});
    EXPECT_TRUE(clock.progress(start).drained());
}

TEST(RenderClock, BoundsNegativeDelayAndCounterOrDeadlineOverflow)
{
    RenderClock clock;
    const RenderClock::TimePoint start{};
    clock.record(Frames{std::numeric_limits<std::size_t>::max()}, start, -1ms);
    EXPECT_EQ(clock.progress(start).drain, DrainStatus::estimated);

    clock.record(Frames{1}, RenderClock::TimePoint::max() - 1ms, 10ms);
    EXPECT_EQ(clock.progress(start).rendered.count(), std::numeric_limits<std::size_t>::max());
    EXPECT_EQ(clock.progress(RenderClock::TimePoint::max() - 1ms).drain, DrainStatus::pending);
    EXPECT_EQ(clock.progress(RenderClock::TimePoint::max()).drain, DrainStatus::estimated);
}

} // namespace

TEST(RenderClock, CallbackAndObservationDoNotAllocate)
{
    RenderClock clock;
    OutputProgress progress;
    const RenderClock::TimePoint start{};
    {
#if WIOLA_TEST_ALLOCATOR_REPLACEMENT
        const wiola::testing::AllocationFailure fail{0};
#endif
        clock.record(Frames{8}, start, 10ms);
        progress = clock.progress(start);
        clock.discard();
    }

    EXPECT_EQ(progress.rendered, Frames{8});
    EXPECT_EQ(progress.drain, DrainStatus::pending);
    EXPECT_TRUE(clock.progress(start).drained());
}

TEST(RenderClock, CallbackPublicationIsMonotonicAcrossThreads)
{
    RenderClock clock;
    std::binary_semaphore entered{0}, proceed{0};
    std::atomic<bool> finished{false};
    std::jthread callback{[&] {
        clock.record(Frames{1}, RenderClock::TimePoint{}, 10ms);
        entered.release();
        proceed.acquire();

        for (unsigned frame = 1; frame < 1000; ++frame)
            clock.record(Frames{1}, RenderClock::TimePoint{RenderClock::Duration{frame}}, 10ms);

        finished.store(true);
    }};
    entered.acquire();
    EXPECT_EQ(clock.progress(RenderClock::TimePoint{}).drain, DrainStatus::pending);
    proceed.release();
    std::size_t prior = 0;

    while (!finished.load()) {
        const auto snapshot = clock.progress(RenderClock::TimePoint{});
        EXPECT_GE(snapshot.rendered.count(), prior);
        EXPECT_LE(snapshot.rendered.count(), 1000U);
        EXPECT_EQ(snapshot.drain, DrainStatus::pending);
        prior = snapshot.rendered.count();
    }

    callback.join();
    EXPECT_EQ(clock.progress(RenderClock::TimePoint::max()).rendered, Frames{1000});
    EXPECT_EQ(clock.progress(RenderClock::TimePoint::max()).drain, DrainStatus::estimated);
}

TEST(RenderClock, DriverBufferingConversionCannotOverflowOrNarrowInvalidValues)
{
    using Seconds = std::chrono::duration<double>;
    EXPECT_EQ(RenderClock::buffering_duration(Seconds{-1}), RenderClock::Duration::zero());
    EXPECT_EQ(RenderClock::buffering_duration(Seconds{0}), RenderClock::Duration::zero());
    EXPECT_EQ(RenderClock::buffering_duration(Seconds{0.25}),
        std::chrono::duration_cast<RenderClock::Duration>(250ms));
    EXPECT_EQ(RenderClock::buffering_duration(Seconds{std::numeric_limits<double>::max()}),
        RenderClock::Duration::max());
    EXPECT_EQ(RenderClock::buffering_duration(Seconds{std::numeric_limits<double>::infinity()}),
        RenderClock::Duration::max());
    EXPECT_EQ(RenderClock::buffering_duration(Seconds{std::numeric_limits<double>::quiet_NaN()}),
        RenderClock::Duration::max());
}
