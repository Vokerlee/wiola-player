/**
 * @file
 * @brief Application-owned control facade and owned listener state.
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

#include "support.hpp"

namespace wiola::app::test {

TEST_F(PlayerControlTest, ScopedObserversShareStateAndDisconnectDuringDelivery)
{
    PlayerControl control{playback, volume};
    ControlObservers::Subscription first, second;
    int calls{};
    first = control.observe([&](const ControlObservation& value) {
        EXPECT_EQ(value.player.volume_position, 42);
        first.reset();
        second.reset();
        ++calls;
    });
    second = control.observe([&](const auto&) { FAIL() << "disconnected client called"; });
    static_cast<void>(control.set_volume(42));
    control.synchronize();
    EXPECT_EQ(calls, 1);
    control.synchronize();
    EXPECT_EQ(calls, 1);
}

TEST_F(PlayerControlTest, ReentrantSynchronizationIsDeferredToTheNextHostTick)
{
    PlayerControl control{playback, volume};
    ControlObservers::Subscription added;
    int calls{}, later{};
    auto subscription = control.observe([&](const auto&) {
        ++calls;
        control.synchronize();
        if (calls == 1)
            added = control.observe([&](const auto&) { ++later; });
    });

    control.synchronize();
    EXPECT_EQ(calls, 1);
    EXPECT_EQ(later, 0);
    control.synchronize();
    EXPECT_EQ(calls, 2);
    EXPECT_EQ(later, 1);
}

TEST_F(PlayerControlTest, DisposingTheFacadeDuringDeliveryRetiresLaterCallbacks)
{
    auto control = std::make_unique<PlayerControl>(playback, volume);
    const auto handle = control->handle();
    auto first = control->observe([&](const auto&) { control.reset(); });
    auto second = control->observe([&](const auto&) { FAIL() << "retired owner called client"; });
    control->synchronize();
    EXPECT_EQ(handle.get(), nullptr);
    EXPECT_TRUE(playback.accepting());
}

TEST(ControlObservers, FailuresNotifyRemainingClientsAndDoNotLeaveDeliveryActive)
{
    ControlObservers observers;
    auto first = observers.observe([](const auto&) { throw std::runtime_error{"client"}; });
    int calls{};
    auto second = observers.observe([&](const auto&) { ++calls; });
    EXPECT_THROW(observers.publish({}), std::runtime_error);
    EXPECT_EQ(calls, 1);
    first.reset();
    observers.publish({});
    EXPECT_EQ(calls, 2);
}

TEST(ControlObservers, SubscriptionCapacityIsBoundedAndExpiredSlotsAreReusable)
{
    ControlObservers observers;
    EXPECT_THROW(static_cast<void>(observers.observe({})), std::invalid_argument);
    std::vector<ControlObservers::Subscription> subscriptions;
    for (std::size_t i = 0; i < ControlObservers::capacity; ++i)
        subscriptions.push_back(observers.observe([](const auto&) { }));
    EXPECT_THROW(static_cast<void>(observers.observe([](const auto&) { })), std::length_error);
    subscriptions.pop_back();
    EXPECT_NO_THROW(subscriptions.push_back(observers.observe([](const auto&) { })));
}

} // namespace wiola::app::test
