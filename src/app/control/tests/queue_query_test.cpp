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

TEST_F(PlayerControlTest, QueuePagesPreserveDuplicateOccurrencesAndTheInstalledIdentity)
{
    PlayerControl control{playback, volume};
    playback.add({
        media::ResourceReference{"test", "one", "One"},
        media::ResourceReference{"test", "one", "One"}
    });
    ASSERT_TRUE(complete_load(playback));
    const auto first = std::get<QueuePage>(control.queue(1));
    ASSERT_EQ(first.tracks.size(), 1);
    ASSERT_TRUE(first.next);
    ASSERT_TRUE(first.installed);
    EXPECT_EQ(first.total, 2);
    EXPECT_EQ(first.selected, first.tracks.front().id);
    EXPECT_EQ(first.installed->occurrence, first.tracks.front().id);

    const auto second = std::get<QueuePage>(control.queue(1, first.next));
    ASSERT_EQ(second.tracks.size(), 1);
    EXPECT_NE(first.tracks.front().id, second.tracks.front().id);
    EXPECT_EQ(first.tracks.front().resource, second.tracks.front().resource);
    EXPECT_FALSE(second.next);

    static_cast<void>(control.set_playback(PlaybackIntent::playing));
    EXPECT_TRUE(std::get<QueuePage>(control.queue()).playing);
    playback.clear();
    EXPECT_TRUE(std::get<QueuePage>(control.queue()).tracks.empty());
    EXPECT_EQ(first.total, 2);
    EXPECT_EQ(std::get<ControlError>(control.queue(1, first.next)), ControlError::stale_target);
}

TEST_F(PlayerControlTest, QueueRejectsForeignMissingAndInvalidCursorsAndClosedAdmission)
{
    PlayerControl control{playback, volume};
    EXPECT_TRUE(std::get<QueuePage>(control.queue()).tracks.empty());
    EXPECT_EQ(std::get<ControlError>(control.queue(0)), ControlError::invalid_argument);
    EXPECT_EQ(std::get<ControlError>(control.queue(QueueControl::maximum_page_size + 1)),
        ControlError::invalid_argument);
    const auto empty = std::get<QueuePage>(control.queue());
    EXPECT_EQ(std::get<ControlError>(control.queue(1, QueueCursor{empty.version, {}})),
        ControlError::stale_target);
    auto foreign = empty.version;
    ++foreign.queue;
    EXPECT_EQ(std::get<ControlError>(control.queue(1, QueueCursor{foreign, {}})),
        ControlError::stale_target);
    playback.stop_accepting();
    EXPECT_EQ(std::get<ControlError>(control.queue()), ControlError::shutting_down);
}

} // namespace wiola::app::test
