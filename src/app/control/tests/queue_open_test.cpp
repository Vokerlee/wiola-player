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

TEST_F(PlayerControlTest, ResolvedOpeningSharesReceiptsAndReportsPersistenceSeparately)
{
    int saves{};
    PlayerControl control{playback, volume, QueueControl::Persist{[&] {
                              ++saves;
                              return ControlDurability::pending;
                          }}};
    const auto result = std::get<ControlEffect>(control.open_resources({
        media::ResourceReference{"test", "one", "One"}
    }));
    EXPECT_TRUE(result.changed);
    EXPECT_EQ(result.accepted_count, 1);
    EXPECT_EQ(result.durability, ControlDurability::pending);
    EXPECT_EQ(saves, 1);
    ASSERT_TRUE(result.operation);
    ASSERT_TRUE(complete_load(playback));
    EXPECT_EQ(std::get<ControlError>(control.set_playback(PlaybackIntent::paused)),
        ControlError::unavailable);
    control.synchronize();
    EXPECT_EQ(control.completions().values.back().request, *result.operation);
}

TEST_F(PlayerControlTest, AFailedQueueWriteDoesNotUndoAcceptedOpening)
{
    PlayerControl control{playback, volume,
        QueueControl::Persist{[]() -> ControlDurability { throw std::runtime_error{"store"}; }}};
    const auto effect = std::get<ControlEffect>(control.open_resources({
        media::ResourceReference{"test", "one", "One"}
    }));
    EXPECT_TRUE(effect.changed);
    EXPECT_EQ(effect.durability, ControlDurability::failed);
    EXPECT_EQ(playback.playlist().tracks().size(), 1);
}

TEST_F(PlayerControlTest, ResolvedOpeningRejectsInvalidAndClosedRequests)
{
    PlayerControl control{playback, volume};
    EXPECT_EQ(std::get<ControlError>(control.open_resources({})), ControlError::invalid_argument);
    EXPECT_EQ(std::get<ControlError>(control.open_resources({media::ResourceReference{}})),
        ControlError::invalid_argument);
    playback.stop_accepting();
    EXPECT_EQ(std::get<ControlError>(control.open_resources({
                  media::ResourceReference{"test", "one", "One"}
    })),
        ControlError::shutting_down);
}

TEST_F(PlayerControlTest, QueuePlaybackTargetsOccurrencesInsteadOfDuplicateResourceNames)
{
    PlayerControl control{playback, volume};
    static_cast<void>(control.open_resources({
        media::ResourceReference{"test", "one", "One"},
        media::ResourceReference{"test", "one", "One"}
    }));
    const auto last = playback.playlist().tracks().back().id();
    const auto effect = std::get<ControlEffect>(control.play_queue(last));
    EXPECT_TRUE(effect.operation);
    EXPECT_EQ(playback.playlist().current()->id(), last);
    EXPECT_EQ(std::get<ControlError>(control.play_queue({})), ControlError::invalid_argument);
    EXPECT_EQ(std::get<ControlError>(control.play_queue({999999})), ControlError::not_found);
    playback.stop_accepting();
    EXPECT_EQ(std::get<ControlError>(control.play_queue(last)), ControlError::shutting_down);
}

TEST_F(PlayerControlTest, QueuePersistenceCanRetireTheFacadeAfterItsEffect)
{
    std::unique_ptr<PlayerControl> control;
    control = std::make_unique<PlayerControl>(playback, volume, QueueControl::Persist{[&] {
        control.reset();
        return ControlDurability::saved;
    }});
    const auto handle = control->handle();
    const auto result = control->open_resources({
        media::ResourceReference{"test", "one", "One"}
    });
    EXPECT_EQ(handle.get(), nullptr);
    EXPECT_TRUE(std::get<ControlEffect>(result).changed);
    EXPECT_EQ(std::get<ControlEffect>(result).durability, ControlDurability::saved);
}

TEST_F(PlayerControlTest, CatalogMediaOpeningPreservesDuplicateSelectionsAndUnavailableCounts)
{
    library::InMemoryRepository repository;
    library::TrackRecord track;
    track.id = {"one"};
    ASSERT_TRUE(repository.put_track(track));
    SearchIndex index;
    CatalogControl catalog{repository, index, [](const auto& record) {
                               return std::optional{
                                   media::ResourceReference{"test", record.id.value, "Song"}
                               };
                           }};
    PlayerControl control{playback, volume};
    const std::array ids{track.id, library::MediaId{"missing"}, track.id};
    EXPECT_EQ(std::get<ControlError>(control.open_media(ids)), ControlError::unavailable);
    control.bind_catalog(catalog.handle());
    const auto effect = std::get<ControlEffect>(control.open_media(ids));
    EXPECT_EQ(effect.accepted_count, 2);
    EXPECT_EQ(effect.unavailable_count, 1);
    EXPECT_EQ(playback.playlist().tracks().size(), 2);
    EXPECT_EQ(std::get<ControlError>(control.open_media({})), ControlError::invalid_argument);
    const std::array missing{library::MediaId{"missing"}};
    EXPECT_EQ(std::get<ControlError>(control.open_media(missing)), ControlError::not_found);
    CatalogControl unresolved{repository, index};
    control.bind_catalog(unresolved.handle());
    EXPECT_EQ(std::get<ControlError>(control.open_media(ids)), ControlError::unavailable);
    playback.stop_accepting();
    EXPECT_EQ(std::get<ControlError>(control.open_media(ids)), ControlError::shutting_down);
}

TEST_F(PlayerControlTest, ResourceResolutionRechecksRetiredCatalogAndPlayerOwners)
{
    library::InMemoryRepository repository;
    library::TrackRecord track;
    track.id = {"one"};
    ASSERT_TRUE(repository.put_track(track));
    SearchIndex index;
    const std::array selected{track.id};
    std::unique_ptr<CatalogControl> catalog;
    catalog = std::make_unique<CatalogControl>(repository, index, [&](const auto&) {
        catalog.reset();
        return std::optional{
            media::ResourceReference{"test", "one", "One"}
        };
    });
    EXPECT_EQ(std::get<ControlError>(catalog->resolve(selected)), ControlError::unavailable);

    auto control = std::make_unique<PlayerControl>(playback, volume);
    CatalogControl active{repository, index, [&](const auto&) {
                              control.reset();
                              return std::optional{
                                  media::ResourceReference{"test", "one", "One"}
                              };
                          }};
    control->bind_catalog(active.handle());
    const auto handle = control->handle();
    EXPECT_EQ(std::get<ControlError>(control->open_media(selected)), ControlError::shutting_down);
    EXPECT_EQ(handle.get(), nullptr);
    EXPECT_TRUE(playback.playlist().empty());
}

TEST_F(PlayerControlTest, ThePortableQueueOwnerRejectsEmptyAndClosedResourceCommands)
{
    PlaybackQueue queue;
    EXPECT_FALSE(queue.replace_with_resources(playback, {}).requested);
    EXPECT_FALSE(queue.append_resources(playback, {}).requested);
    playback.stop_accepting();
    const std::vector resources{
        media::ResourceReference{"test", "one", "One"}
    };
    EXPECT_FALSE(queue.replace_with_resources(playback, resources).requested);
    EXPECT_FALSE(queue.append_resources(playback, resources).requested);
}

} // namespace wiola::app::test
