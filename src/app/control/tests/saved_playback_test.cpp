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

namespace wiola::app::test {
namespace {

class SavedPlaybackTest : public PlayerControlTest {
protected:
    void SetUp() override
    {
        library::TrackRecord track;
        track.id = {"one"};
        track.locations = {"cached"};
        ASSERT_TRUE(repository.put_track(track));
        library::TrackRecord absent;
        absent.id = {"absent"};
        ASSERT_TRUE(repository.put_track(absent));
        playlist = repository.create_playlist("Playlist");
        missing = *repository.append_track(playlist, absent.id);
        first = *repository.append_track(playlist, track.id);
        second = *repository.append_track(playlist, track.id);
        control.bind_catalog(catalog.handle());
    }

    library::InMemoryRepository repository;
    SearchIndex index;
    CatalogControl catalog{repository, index,
        [](const auto& track) -> std::optional<media::ResourceReference> {
            if (track.locations.empty())
                return {};
            return media::ResourceReference{"test", track.id.value, "Song"};
        }};
    int saves{};
    PlayerControl control{playback, volume, QueueControl::Persist{[this] {
                              ++saves;
                              return ControlDurability::saved;
                          }}};
    library::PlaylistId playlist;
    library::PlaylistEntryId first, second, missing;
};

} // namespace

TEST_F(SavedPlaybackTest, SavedPlaybackPreservesOrderDuplicateSelectionAndSkippedCounts)
{
    const auto effect = std::get<ControlEffect>(control.open_playlist(playlist, second));
    EXPECT_EQ(effect.accepted_count, 2);
    EXPECT_EQ(effect.unavailable_count, 1);
    EXPECT_EQ(effect.durability, ControlDurability::saved);
    EXPECT_EQ(playback.playlist().position(), 1);
    EXPECT_EQ(saves, 1);
    ASSERT_TRUE(effect.operation);
    ASSERT_TRUE(complete_load(playback));
    control.synchronize();
    EXPECT_EQ(control.completions().values.back().request, *effect.operation);
}

TEST_F(SavedPlaybackTest, InvalidMissingUnavailableAndClosedTargetsDoNotReplaceTheQueue)
{
    ASSERT_TRUE(std::holds_alternative<ControlEffect>(control.open_playlist(playlist, first)));
    const auto current = playback.playlist().current()->id();
    EXPECT_EQ(std::get<ControlError>(control.open_playlist({})), ControlError::invalid_argument);
    EXPECT_EQ(std::get<ControlError>(control.open_playlist(playlist, library::PlaylistEntryId{})),
        ControlError::invalid_argument);
    EXPECT_EQ(std::get<ControlError>(control.open_playlist({"deleted"})), ControlError::not_found);
    EXPECT_EQ(std::get<ControlError>(control.open_playlist(playlist,
                  library::PlaylistEntryId{"deleted"})),
        ControlError::not_found);
    EXPECT_EQ(std::get<ControlError>(control.open_playlist(playlist, missing)),
        ControlError::unavailable);
    const auto empty = repository.create_playlist("Empty");
    EXPECT_EQ(std::get<ControlError>(control.open_playlist(empty)), ControlError::unavailable);
    EXPECT_EQ(playback.playlist().current()->id(), current);
    EXPECT_EQ(saves, 1);
    CatalogControl unresolved{repository, index};
    control.bind_catalog(unresolved.handle());
    EXPECT_EQ(std::get<ControlError>(control.open_playlist(playlist)), ControlError::unavailable);
    control.bind_catalog({});
    EXPECT_EQ(std::get<ControlError>(control.open_playlist(playlist)), ControlError::unavailable);
    playback.stop_accepting();
    EXPECT_EQ(std::get<ControlError>(control.open_playlist(playlist)), ControlError::shutting_down);
    QueueControl queue{playback};
    EXPECT_EQ(std::get<ControlError>(queue.replace_saved(catalog, playlist)),
        ControlError::shutting_down);
}

TEST_F(SavedPlaybackTest, DeletingTheSavedSourceDoesNotRetargetAnAcceptedLoad)
{
    const auto effect = std::get<ControlEffect>(control.open_playlist(playlist, second));
    ASSERT_TRUE(repository.delete_playlist(playlist));
    ASSERT_TRUE(complete_load(playback));
    control.synchronize();
    EXPECT_EQ(control.completions().values.back().request, *effect.operation);
    EXPECT_EQ(playback.playlist().position(), 1);
}

} // namespace wiola::app::test
