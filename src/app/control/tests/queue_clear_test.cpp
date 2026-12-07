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

TEST_F(PlayerControlTest, ClearingStopsTheExistingSessionAndCanRetryAnUnchangedFailedSave)
{
    bool fail{};
    int saves{};
    PlayerControl control{playback, volume, QueueControl::Persist{[&] {
                              ++saves;
                              return fail ? ControlDurability::failed : ControlDurability::saved;
                          }}};
    static_cast<void>(control.open_resources({
        media::ResourceReference{"test", "one", "One"}
    }));
    ASSERT_TRUE(complete_load(playback));
    static_cast<void>(control.set_playback(PlaybackIntent::playing));
    fail = true;
    const auto effect = std::get<ControlEffect>(control.clear_queue());
    EXPECT_TRUE(effect.changed);
    EXPECT_EQ(effect.accepted_count, 1);
    EXPECT_EQ(effect.durability, ControlDurability::failed);
    EXPECT_TRUE(playback.playlist().empty());
    EXPECT_FALSE(playback.playing());
    fail = false;
    const auto retried = std::get<ControlEffect>(control.clear_queue());
    EXPECT_FALSE(retried.changed);
    EXPECT_EQ(retried.durability, ControlDurability::saved);
    EXPECT_EQ(saves, 3);
}

TEST_F(PlayerControlTest, ShutdownRejectsClearingWithoutWritingOrRemovingTheQueue)
{
    int saves{};
    PlayerControl control{playback, volume, QueueControl::Persist{[&] {
                              ++saves;
                              return ControlDurability::saved;
                          }}};
    static_cast<void>(control.open_resources({
        media::ResourceReference{"test", "one", "One"}
    }));
    playback.stop_accepting();
    EXPECT_EQ(std::get<ControlError>(control.clear_queue()), ControlError::shutting_down);
    EXPECT_EQ(playback.playlist().tracks().size(), 1);
    EXPECT_EQ(saves, 1);
}

TEST_F(PlayerControlTest, ClearingAnUninstalledLoadRetiresItsOriginalReceipt)
{
    PlayerControl control{playback, volume};
    const auto opened = std::get<ControlEffect>(control.open_resources({
        media::ResourceReference{"test", "one", "One"}
    }));
    ASSERT_TRUE(opened.operation);
    static_cast<void>(control.clear_queue());
    const auto completed = control.completions();
    ASSERT_EQ(completed.values.size(), 1);
    EXPECT_EQ(completed.values.front().request, *opened.operation);
    EXPECT_EQ(completed.values.front().status, ControlCompletionStatus::retired);
    EXPECT_FALSE(playback.loaded());
}

} // namespace wiola::app::test
