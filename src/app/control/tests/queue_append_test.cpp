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

#include <wiola/library/in_memory_repository.hpp>

#include <array>

namespace wiola::app::test {

TEST_F(PlayerControlTest, TemporaryAppendKeepsThePlayingOccurrenceAndClearsRepeat)
{
    int saves{};
    PlayerControl control{playback, volume, QueueControl::Persist{[&] {
                              ++saves;
                              return ControlDurability::saved;
                          }}};
    static_cast<void>(control.open_resources({
        media::ResourceReference{"test", "one", "One"}
    }));
    ASSERT_TRUE(complete_load(playback));
    static_cast<void>(control.set_playback(PlaybackIntent::playing));
    static_cast<void>(control.set_repeat(engine::RepeatMode::all));
    const auto before = control.state();
    const auto effect = std::get<ControlEffect>(control.append_resources({
        media::ResourceReference{"test", "one",  "One" },
        media::ResourceReference{"test", "tail", "Tail"}
    }));
    EXPECT_EQ(effect.accepted_count, 2);
    EXPECT_FALSE(effect.operation);
    EXPECT_EQ(saves, 2);
    EXPECT_EQ(control.state().occurrence, before.occurrence);
    EXPECT_EQ(control.state().playback.identity, before.playback.identity);
    EXPECT_EQ(control.state().playback.state, before.playback.state);
    EXPECT_EQ(control.state().repeat, engine::RepeatMode::none);
    EXPECT_EQ(playback.playlist().tracks().size(), 3);
}

TEST_F(PlayerControlTest, AppendingToAnEmptyQueueReportsItsLoadAndRejectsInvalidOrClosedWork)
{
    PlayerControl control{playback, volume};
    const auto effect = std::get<ControlEffect>(control.append_resources({
        media::ResourceReference{"test", "one", "One"}
    }));
    ASSERT_TRUE(effect.operation);
    EXPECT_NE(effect.operation->id, 0);
    EXPECT_EQ(std::get<ControlError>(control.append_resources({})), ControlError::invalid_argument);
    EXPECT_EQ(std::get<ControlError>(control.append_resources({media::ResourceReference{}})),
        ControlError::invalid_argument);
    playback.stop_accepting();
    EXPECT_EQ(std::get<ControlError>(control.append_resources({
                  media::ResourceReference{"test", "one", "One"}
    })),
        ControlError::shutting_down);
}

TEST_F(PlayerControlTest, CatalogAppendUsesTheSharedResolvedSelectionAndCountsMissingMedia)
{
    library::InMemoryRepository repository;
    library::TrackRecord track;
    track.id = {"one"};
    ASSERT_TRUE(repository.put_track(track));
    SearchIndex index;
    CatalogControl catalog{repository, index, [](const auto& record) {
                               return std::optional{
                                   media::ResourceReference{"test", record.id.value, "One"}
                               };
                           }};
    PlayerControl control{playback, volume};
    control.bind_catalog(catalog.handle());
    const std::array selected{track.id, library::MediaId{"missing"}, track.id};
    const auto effect = std::get<ControlEffect>(control.append_media(selected));
    EXPECT_EQ(effect.accepted_count, 2);
    EXPECT_EQ(effect.unavailable_count, 1);
    EXPECT_EQ(playback.playlist().tracks().size(), 2);
    EXPECT_TRUE(repository.playlists().empty());
}

} // namespace wiola::app::test
