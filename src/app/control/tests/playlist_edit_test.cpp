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
#include <type_traits>

namespace wiola::app::test {

static_assert(std::is_same_v<decltype(ControlEffect{}.persistence),
    std::shared_ptr<const library::CommitReceipt>>);

namespace {

class PlaylistEditTest : public PlayerControlTest {
protected:
    void SetUp() override
    {
        library::TrackRecord track;
        track.id = {"one"};
        ASSERT_TRUE(repository.put_track(track));
        playlist = repository.create_playlist("Playlist");
        first = *repository.append_track(playlist, track.id);
        second = *repository.append_track(playlist, track.id);
        control.bind_catalog(catalog.handle());
    }

    library::InMemoryRepository repository;
    SearchIndex index;
    bool fail{}, deferred{};
    int commits{};
    std::shared_ptr<library::CommitReceipt> receipt;
    CatalogControl catalog{repository, index, {}, [this](const auto&) -> library::CommitResult {
                               ++commits;
                               if (fail)
                                   return false;
                               if (deferred) {
                                   const auto revision =
                                       repository.staged_delta()->changes.revision;
                                   receipt = std::make_shared<library::CommitReceipt>(revision);
                                   return library::CommitResult::accepted(revision, receipt);
                               }
                               return true;
                           }};
    PlayerControl control{playback, volume};
    library::PlaylistId playlist;
    library::PlaylistEntryId first, second;
};

} // namespace

TEST_F(PlaylistEditTest, ExplicitAppendPreservesDuplicatesAndReportsSkippedInputs)
{
    const auto effect = std::get<ControlEffect>(control.append_playlist(playlist,
        {
            {{"one"}, {}},
            {{"one"}, {}},
            {{},      {}}
    }));
    EXPECT_TRUE(effect.changed);
    EXPECT_EQ(effect.accepted_count, 2);
    EXPECT_EQ(effect.unavailable_count, 1);
    EXPECT_EQ(effect.durability, ControlDurability::saved);
    EXPECT_EQ(effect.persistence_revision, repository.change_revision());
    EXPECT_EQ(commits, 1);
    ASSERT_EQ(repository.playlist(playlist)->entries.size(), 4);
    EXPECT_NE(repository.playlist(playlist)->entries[2].id,
        repository.playlist(playlist)->entries[3].id);
    EXPECT_TRUE(playback.playlist().empty());
}

TEST_F(PlaylistEditTest, RemovalRetainsOtherDuplicatesAndRejectsStaleBatchesBeforeCommit)
{
    const std::array selected{first, first};
    const auto effect =
        std::get<ControlEffect>(control.remove_playlist_entries(playlist, selected));
    EXPECT_EQ(effect.accepted_count, 1);
    EXPECT_EQ(effect.durability, ControlDurability::saved);
    ASSERT_EQ(repository.playlist(playlist)->entries.size(), 1);
    EXPECT_EQ(repository.playlist(playlist)->entries.front().id, second);
    const std::array stale{second, library::PlaylistEntryId{"deleted"}};
    EXPECT_EQ(std::get<ControlError>(control.remove_playlist_entries(playlist, stale)),
        ControlError::not_found);
    EXPECT_EQ(commits, 1);
    EXPECT_EQ(repository.playlist(playlist)->entries.size(), 1);
}

TEST_F(PlaylistEditTest, RejectedWritesRollBackAndDeferredReceiptsRemainIndependent)
{
    fail = true;
    const auto rejected = std::get<ControlEffect>(control.append_playlist(playlist,
        {
            {{"new"}, "new.wav"}
    }));
    EXPECT_FALSE(rejected.changed);
    EXPECT_EQ(rejected.durability, ControlDurability::failed);
    EXPECT_EQ(repository.track({"new"}), nullptr);
    EXPECT_EQ(repository.playlist(playlist)->entries.size(), 2);
    const std::array selected{first};
    const auto removal =
        std::get<ControlEffect>(control.remove_playlist_entries(playlist, selected));
    EXPECT_FALSE(removal.changed);
    EXPECT_EQ(removal.durability, ControlDurability::failed);
    EXPECT_EQ(repository.playlist(playlist)->entries.size(), 2);

    fail = false;
    deferred = true;
    auto client = std::make_unique<PlayerControl>(playback, volume);
    client->bind_catalog(catalog.handle());
    const auto accepted = std::get<ControlEffect>(client->append_playlist(playlist,
        {
            {{"one"}, {}}
    }));
    EXPECT_TRUE(accepted.changed);
    EXPECT_EQ(accepted.durability, ControlDurability::pending);
    ASSERT_TRUE(accepted.persistence);
    EXPECT_EQ(accepted.persistence, receipt);
    client.reset();
    std::vector<library::DurabilityEvent> events;
    accepted.persistence->observe([&](auto event) { events.push_back(event); });
    receipt->notify(false);
    EXPECT_FALSE(accepted.persistence->durable());
    receipt->notify(true);
    EXPECT_TRUE(accepted.persistence->durable());
    ASSERT_EQ(events.size(), 2);
    EXPECT_EQ(events[0].revision, accepted.persistence_revision);
    EXPECT_FALSE(events[0].durable);
    EXPECT_TRUE(events[1].durable);
}

TEST_F(PlaylistEditTest, InvalidDeletedReadOnlyAndClosedTargetsHaveTypedOutcomes)
{
    const std::vector<MediaTransfer> media{
        {{"one"}, {}}
    };
    const std::array selected{first};
    EXPECT_EQ(std::get<ControlError>(control.append_playlist({}, media)),
        ControlError::invalid_argument);
    EXPECT_EQ(std::get<ControlError>(control.append_playlist(playlist, {})),
        ControlError::invalid_argument);
    EXPECT_EQ(std::get<ControlError>(control.append_playlist({"deleted"}, media)),
        ControlError::not_found);
    EXPECT_EQ(std::get<ControlError>(control.append_playlist(playlist,
                  {
                      {{}, {}}
    })),
        ControlError::unavailable);
    EXPECT_EQ(std::get<ControlError>(control.remove_playlist_entries({}, selected)),
        ControlError::invalid_argument);
    EXPECT_EQ(std::get<ControlError>(control.remove_playlist_entries(playlist, {})),
        ControlError::invalid_argument);
    const std::array invalid{library::PlaylistEntryId{}};
    EXPECT_EQ(std::get<ControlError>(control.remove_playlist_entries(playlist, invalid)),
        ControlError::invalid_argument);
    EXPECT_EQ(std::get<ControlError>(control.remove_playlist_entries({"deleted"}, selected)),
        ControlError::not_found);

    CatalogControl readonly{repository, index};
    control.bind_catalog(readonly.handle());
    EXPECT_EQ(std::get<ControlError>(control.append_playlist(playlist, media)),
        ControlError::unavailable);
    EXPECT_EQ(std::get<ControlError>(control.remove_playlist_entries(playlist, selected)),
        ControlError::unavailable);
    control.bind_catalog({});
    EXPECT_EQ(std::get<ControlError>(control.append_playlist(playlist, media)),
        ControlError::unavailable);
    EXPECT_EQ(std::get<ControlError>(control.remove_playlist_entries(playlist, selected)),
        ControlError::unavailable);
    playback.stop_accepting();
    EXPECT_EQ(std::get<ControlError>(control.append_playlist(playlist, media)),
        ControlError::shutting_down);
    EXPECT_EQ(std::get<ControlError>(control.remove_playlist_entries(playlist, selected)),
        ControlError::shutting_down);
    EXPECT_EQ(commits, 0);
}

} // namespace wiola::app::test
