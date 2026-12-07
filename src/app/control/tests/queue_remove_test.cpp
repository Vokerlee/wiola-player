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

#include <array>

namespace wiola::app::test {

TEST_F(PlayerControlTest, RemovalUsesOccurrenceIdentityAndKeepsOtherDuplicates)
{
    int saves{};
    PlayerControl control{playback, volume, QueueControl::Persist{[&] {
                              ++saves;
                              return ControlDurability::saved;
                          }}};
    static_cast<void>(control.open_resources({
        media::ResourceReference{"test", "one",  "One" },
        media::ResourceReference{"test", "one",  "One" },
        media::ResourceReference{"test", "tail", "Tail"}
    }));
    ASSERT_TRUE(complete_load(playback));
    static_cast<void>(control.set_playback(PlaybackIntent::playing));
    const auto installed = control.state().playback.identity;
    const auto first = playback.playlist().tracks()[0].id();
    const auto duplicate = playback.playlist().tracks()[1].id();
    const auto tail = playback.playlist().tracks()[2].id();
    const std::array selected{first, tail};
    const auto effect = std::get<ControlEffect>(control.remove_queue(selected));
    EXPECT_EQ(effect.accepted_count, 2);
    EXPECT_EQ(effect.durability, ControlDurability::saved);
    EXPECT_EQ(saves, 2);
    ASSERT_EQ(playback.playlist().tracks().size(), 1);
    EXPECT_EQ(playback.playlist().tracks().front().id(), duplicate);
    EXPECT_EQ(control.state().playback.identity, installed);
    EXPECT_TRUE(playback.playing());
}

TEST_F(PlayerControlTest, StaleOrDuplicateRemovalTargetsRejectBeforeAnyQueueMutation)
{
    PlayerControl control{playback, volume};
    static_cast<void>(control.open_resources({
        media::ResourceReference{"test", "one", "One"}
    }));
    const auto id = playback.playlist().tracks().front().id();
    const std::array stale{id, engine::QueueEntryId{999999}};
    EXPECT_EQ(std::get<ControlError>(control.remove_queue(stale)), ControlError::not_found);
    EXPECT_EQ(playback.playlist().tracks().size(), 1);
    const std::array duplicate{id, id};
    EXPECT_EQ(std::get<ControlError>(control.remove_queue(duplicate)),
        ControlError::invalid_argument);
    const std::array invalid{engine::QueueEntryId{}};
    EXPECT_EQ(std::get<ControlError>(control.remove_queue(invalid)),
        ControlError::invalid_argument);
    EXPECT_EQ(std::get<ControlError>(control.remove_queue({})), ControlError::invalid_argument);
    playback.stop_accepting();
    const std::array selected{id};
    EXPECT_EQ(std::get<ControlError>(control.remove_queue(selected)), ControlError::shutting_down);
}

} // namespace wiola::app::test
