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

class PlaylistQueryTest : public PlayerControlTest {
protected:
    void SetUp() override
    {
        library::RepositoryTransaction edit{repository, [](const auto&) { return true; }};
        library::TrackRecord track;
        track.id = {"one"};
        track.embedded.title = "Song";
        ASSERT_TRUE(repository.put_track(track));
        first = repository.create_playlist("First");
        second = repository.create_playlist("Second");
        one = *repository.append_track(first, track.id);
        two = *repository.append_track(first, track.id);
        ASSERT_TRUE(edit.commit());
        control.bind_catalog(catalog.handle());
    }

    library::InMemoryRepository repository;
    SearchIndex index;
    CatalogControl catalog{repository, index};
    PlayerControl control{playback, volume};
    library::PlaylistId first, second;
    library::PlaylistEntryId one, two;
};

} // namespace

TEST_F(PlaylistQueryTest, QueriesSavedEntriesWithoutOpeningDocumentsOrCollapsingDuplicates)
{
    const auto page = std::get<PlaylistPage>(control.playlists(1));
    ASSERT_EQ(page.playlists.size(), 1);
    EXPECT_EQ(page.playlists.front().id, first);
    EXPECT_EQ(page.playlists.front().entries, 2);
    ASSERT_TRUE(page.next);
    const auto next = std::get<PlaylistPage>(control.playlists(1, page.next));
    ASSERT_EQ(next.playlists.size(), 1);
    EXPECT_EQ(next.playlists.front().id, second);
    EXPECT_FALSE(next.next);

    const auto entries = std::get<PlaylistEntriesPage>(control.entries(first, 1));
    ASSERT_EQ(entries.entries.size(), 1);
    EXPECT_EQ(entries.entries.front().id, one);
    ASSERT_TRUE(entries.next);
    const auto rest = std::get<PlaylistEntriesPage>(control.entries(first, 1, entries.next));
    ASSERT_EQ(rest.entries.size(), 1);
    EXPECT_EQ(rest.entries.front().id, two);
    EXPECT_EQ(rest.entries.front().media, entries.entries.front().media);
    ASSERT_TRUE(rest.entries.front().track);
    EXPECT_EQ(rest.entries.front().track->title, "Song");
    EXPECT_FALSE(playback.loaded());
}

TEST_F(PlaylistQueryTest, ChangedCatalogsAndForeignPlaylistCursorsAreRejected)
{
    const auto page = std::get<PlaylistPage>(control.playlists(1));
    const auto entries = std::get<PlaylistEntriesPage>(control.entries(first, 1));
    EXPECT_EQ(std::get<ControlError>(control.entries(second, 1, entries.next)),
        ControlError::stale_target);
    {
        library::RepositoryTransaction edit{repository, [](const auto&) { return true; }};
        ASSERT_TRUE(repository.rename_playlist(first, "Renamed"));
        ASSERT_TRUE(edit.commit());
    }
    EXPECT_EQ(std::get<ControlError>(control.playlists(1, page.next)), ControlError::stale_target);
    EXPECT_EQ(std::get<ControlError>(control.entries(first, 1, entries.next)),
        ControlError::stale_target);
    EXPECT_EQ(std::get<PlaylistEntriesPage>(control.entries(first)).playlist.id, first);
    EXPECT_EQ(page.playlists.front().name, "First");
}

TEST_F(PlaylistQueryTest, EmptyDeletedInvalidAndClosedQueriesHaveTypedOutcomes)
{
    EXPECT_TRUE(std::get<PlaylistEntriesPage>(control.entries(second)).entries.empty());
    EXPECT_EQ(std::get<ControlError>(control.entries({"missing"})), ControlError::not_found);
    EXPECT_EQ(std::get<ControlError>(control.entries({})), ControlError::invalid_argument);
    EXPECT_EQ(std::get<ControlError>(control.entries(first, 0)), ControlError::invalid_argument);
    EXPECT_EQ(std::get<ControlError>(control.playlists(0)), ControlError::invalid_argument);
    EXPECT_EQ(std::get<ControlError>(control.playlists(CatalogControl::maximum_page_size + 1)),
        ControlError::invalid_argument);

    const auto version = std::get<PlaylistEntriesPage>(control.entries(first)).version;
    EXPECT_EQ(std::get<ControlError>(control.entries(first, 1,
                  PlaylistEntryCursor{version, first, 3})),
        ControlError::stale_target);
    control.bind_catalog({});
    EXPECT_EQ(std::get<ControlError>(control.entries(first)), ControlError::unavailable);
    EXPECT_EQ(std::get<ControlError>(control.playlists()), ControlError::unavailable);
    playback.stop_accepting();
    EXPECT_EQ(std::get<ControlError>(control.entries(first)), ControlError::shutting_down);
    EXPECT_EQ(std::get<ControlError>(control.playlists()), ControlError::shutting_down);
}

} // namespace wiola::app::test
