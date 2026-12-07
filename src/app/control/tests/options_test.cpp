/**
 * @file
 * @brief Portable control state, structural ownership and client observation.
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

TEST_F(PlayerControlTest, ExplicitRepeatSettingsNeverCycleTheAcceptedState)
{
    PlayerControl control{playback, volume};
    for (const auto repeat :
        {engine::RepeatMode::all, engine::RepeatMode::track, engine::RepeatMode::none}) {
        EXPECT_TRUE(std::get<ControlEffect>(control.set_repeat(repeat)).changed);
        EXPECT_FALSE(std::get<ControlEffect>(control.set_repeat(repeat)).changed);
        EXPECT_EQ(control.state().repeat, repeat);
    }

    EXPECT_EQ(std::get<ControlError>(control.set_repeat(static_cast<engine::RepeatMode>(99))),
        ControlError::invalid_argument);
    EXPECT_EQ(settings.writes, 0);
}

TEST_F(PlayerControlTest, ShufflePreservesTheCurrentOccurrenceAndRepeatedRequestsKeepOrder)
{
    PlayerControl control{playback, volume};
    playback.add({
        media::ResourceReference{"test", "one", "One"},
        media::ResourceReference{"test", "two", "Two"},
        media::ResourceReference{"test", "one", "One"}
    });
    const auto current = control.state().occurrence;

    static_cast<void>(control.set_shuffled(true));
    const auto first = playback.playlist().tracks();
    std::vector<engine::QueueEntryId> order;
    for (const auto& entry : first)
        order.push_back(entry.id());

    EXPECT_FALSE(std::get<ControlEffect>(control.set_shuffled(true)).changed);
    EXPECT_EQ(control.state().occurrence, current);
    for (std::size_t i = 0; i < order.size(); ++i)
        EXPECT_EQ(playback.playlist().tracks()[i].id(), order[i]);

    EXPECT_TRUE(std::get<ControlEffect>(control.set_shuffled(false)).changed);
    EXPECT_FALSE(control.state().shuffled);
    EXPECT_EQ(control.state().occurrence, current);
}

TEST_F(PlayerControlTest, ClosedAdmissionRejectsPlaybackOptionsWithoutMutation)
{
    PlayerControl control{playback, volume};
    playback.stop_accepting();
    EXPECT_EQ(std::get<ControlError>(control.set_repeat(engine::RepeatMode::all)),
        ControlError::shutting_down);
    EXPECT_EQ(std::get<ControlError>(control.set_shuffled(true)), ControlError::shutting_down);
    EXPECT_EQ(control.state().repeat, engine::RepeatMode::none);
    EXPECT_FALSE(control.state().shuffled);
}

} // namespace wiola::app::test
