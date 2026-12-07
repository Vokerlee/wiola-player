/**
 * @file
 * @brief Explicit saved-playlist playback queue regression tests.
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

#include <fakes/decoder.hpp>
#include <fakes/output.hpp>
#include <fakes/provider.hpp>
#include <wiola/app/playback/playback_queue.hpp>
#include <wiola/library/in_memory_repository.hpp>
#include <wiola/media/codecs/ffmpeg/composition.hpp>
#include <wiola/media/local/resource.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <thread>

namespace {

std::optional<wiola::media::ResourceReference> resolve(const wiola::library::TrackRecord& track)
{
    if (track.locations.empty())
        return {};
    return wiola::media::local_resource(wiola::library::preferred_location(track));
}

std::vector<wiola::media::ResourceReference>
resources(std::initializer_list<std::filesystem::path> paths)
{
    return wiola::media::local_resources(std::span{paths.begin(), paths.size()});
}

TEST(PlaybackQueue, ReplacesTheQueueOnlyThroughAnExplicitSavedPlaylistLoad)
{
    wiola::app::PlaybackService playback{wiola::testing::passive_output,
        wiola::codec::ffmpeg::make_provider()};

    wiola::library::InMemoryRepository repository;
    wiola::library::TrackRecord media;
    media.id = wiola::library::MediaId{"media-1"};
    media.locations = {"first.wav", "backup.wav"};
    ASSERT_TRUE(repository.put_track(media));

    const auto playlist = repository.create_playlist("Favorites");

    ASSERT_TRUE(repository.append_track(playlist, media.id));
    ASSERT_TRUE(repository.append_track(playlist, media.id));

    wiola::app::PlaybackQueue queue;
    const wiola::app::PlaybackQueueResult result =
        queue.replace_with_saved_playlist(playback, repository, playlist, resolve);

    EXPECT_TRUE(result.requested);
    EXPECT_EQ(result.queued, 2);
    EXPECT_EQ(result.unavailable, 0);
    ASSERT_EQ(playback.playlist().tracks().size(), 2);
    EXPECT_EQ(playback.playlist().tracks()[0].resource(),
        wiola::media::local_resource(std::filesystem::path{"first.wav"}));
    EXPECT_EQ(playback.playlist().tracks()[1].resource(),
        wiola::media::local_resource(std::filesystem::path{"first.wav"}));
}

TEST(PlaybackQueue, DoesNotReplaceTheQueueForMissingOrUnavailablePlaylists)
{
    wiola::app::PlaybackService playback{wiola::testing::passive_output,
        wiola::codec::ffmpeg::make_provider()};

    playback.add({wiola::media::local_resource("existing.wav")});

    wiola::library::InMemoryRepository repository;
    wiola::library::TrackRecord unavailable;
    unavailable.id = wiola::library::MediaId{"missing-location"};
    ASSERT_TRUE(repository.put_track(unavailable));

    const auto playlist = repository.create_playlist("Unavailable");

    ASSERT_TRUE(repository.append_track(playlist, unavailable.id));

    wiola::app::PlaybackQueue queue;
    const wiola::app::PlaybackQueueResult unavailable_result =
        queue.replace_with_saved_playlist(playback, repository, playlist, resolve);
    const wiola::app::PlaybackQueueResult missing_result =
        queue.replace_with_saved_playlist(playback, repository,
            wiola::library::PlaylistId{"missing"}, resolve);

    EXPECT_FALSE(unavailable_result.requested);
    EXPECT_EQ(unavailable_result.unavailable, 1);
    EXPECT_EQ(unavailable_result.queued, 0);
    EXPECT_FALSE(missing_result.requested);
    ASSERT_EQ(playback.playlist().tracks().size(), 1);
    EXPECT_EQ(playback.playlist().tracks()[0].resource(),
        wiola::media::local_resource(std::filesystem::path{"existing.wav"}));
}

TEST(PlaybackQueue, AppendsWorkspaceSelectionsWithoutReplacingTheCurrentQueue)
{
    wiola::app::PlaybackService playback{wiola::testing::passive_output,
        wiola::codec::ffmpeg::make_provider()};

    playback.add({wiola::media::local_resource("existing.wav")});

    wiola::app::PlaybackQueue queue;
    const auto result = queue.append_resources(playback, resources({"one.wav", "two.wav"}));

    EXPECT_TRUE(result.requested);
    EXPECT_EQ(result.queued, 2);
    ASSERT_EQ(playback.playlist().tracks().size(), 3);
    EXPECT_EQ(playback.playlist().tracks()[0].resource(),
        wiola::media::local_resource(std::filesystem::path{"existing.wav"}));
    EXPECT_EQ(playback.playlist().tracks()[1].resource(),
        wiola::media::local_resource(std::filesystem::path{"one.wav"}));
    EXPECT_EQ(playback.playlist().tracks()[2].resource(),
        wiola::media::local_resource(std::filesystem::path{"two.wav"}));
}

TEST(PlaybackQueue, SelectsTheRequestedDuplicateOccurrenceAndNeverFallsBackForUnknownIds)
{
    wiola::app::PlaybackService playback{wiola::testing::passive_output,
        wiola::codec::ffmpeg::make_provider()};

    wiola::library::InMemoryRepository repository;
    wiola::library::TrackRecord track;
    track.id = {"same"};
    track.locations = {"duplicate.wav"};
    ASSERT_TRUE(repository.put_track(track));

    const auto playlist = repository.create_playlist("Duplicate");
    const auto first = repository.append_track(playlist, track.id),
               second = repository.append_track(playlist, track.id);

    ASSERT_TRUE(first);
    ASSERT_TRUE(second);

    const auto result = wiola::app::PlaybackQueue{}.replace_with_saved_playlist(playback,
        repository, playlist, resolve, *second);

    ASSERT_TRUE(result.requested);
    EXPECT_EQ(playback.playlist().position(), 1);

    const auto before = playback.playlist().tracks()[1].id();

    EXPECT_FALSE(wiola::app::PlaybackQueue{}
            .replace_with_saved_playlist(playback, repository, playlist, resolve,
                wiola::library::PlaylistEntryId{"unknown"})
            .requested);
    EXPECT_EQ(playback.playlist().tracks()[1].id(), before);
    EXPECT_EQ(playback.playlist().position(), 1);
}

TEST(PlaybackQueue, SkippedUnavailableEntriesDoNotRetargetTheRequestedPlaylistOccurrence)
{
    wiola::app::PlaybackService playback{wiola::testing::passive_output,
        wiola::testing::FakeMediaProvider::unavailable()};
    wiola::library::InMemoryRepository repository;
    wiola::library::TrackRecord first, second, unavailable;
    first.id = {"first"};
    first.locations = {"first.wav"};
    second.id = {"second"};
    second.locations = {"second.wav"};
    unavailable.id = {"unavailable"};
    ASSERT_TRUE(repository.put_track(first));
    ASSERT_TRUE(repository.put_track(second));
    ASSERT_TRUE(repository.put_track(unavailable));

    const auto playlist = repository.create_playlist("Mixed availability");
    const auto missing = repository.append_track(playlist, unavailable.id);
    ASSERT_TRUE(missing);
    ASSERT_TRUE(repository.append_track(playlist, first.id));
    ASSERT_TRUE(repository.append_track(playlist, unavailable.id));
    ASSERT_TRUE(repository.append_track(playlist, second.id));
    const auto duplicate = repository.append_track(playlist, first.id);
    ASSERT_TRUE(duplicate);

    const auto result = wiola::app::PlaybackQueue{}.replace_with_saved_playlist(playback,
        repository, playlist, resolve, *duplicate);
    ASSERT_TRUE(result.requested);
    EXPECT_EQ(result.queued, 3);
    EXPECT_EQ(result.unavailable, 2);
    ASSERT_EQ(playback.playlist().position(), 2);
    const auto selected = playback.playlist().current()->id();
    EXPECT_EQ(playback.playlist().current()->resource(), wiola::media::local_resource("first.wav"));

    const auto rejected = wiola::app::PlaybackQueue{}.replace_with_saved_playlist(playback,
        repository, playlist, resolve, *missing);
    EXPECT_FALSE(rejected.requested);
    EXPECT_EQ(rejected.unavailable, 2);
    EXPECT_EQ(playback.playlist().tracks().size(), 3);
    EXPECT_EQ(playback.playlist().position(), 2);
    EXPECT_EQ(playback.playlist().current()->id(), selected);
}

TEST(PlaybackQueue, AppendingDuplicateMediaKeepsThePlayingOccurrenceAndTransportState)
{
    wiola::app::PlaybackService playback{wiola::testing::passive_output,
        wiola::testing::FakeMediaProvider::decoder_only([](const auto&, const auto&) {
            return wiola::media::DecoderOpenResult{std::make_unique<wiola::testing::FakeDecoder>()};
        })};
    wiola::app::PlaybackQueue queue;
    ASSERT_TRUE(queue
            .replace_with_resources(playback, resources({"same.wav", "other.wav", "same.wav"}))
            .requested);
    ASSERT_TRUE(playback.play_track(2));

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{5};
    while (playback.reading() && std::chrono::steady_clock::now() < deadline)
        std::this_thread::yield();
    ASSERT_FALSE(playback.reading());
    static_cast<void>(playback.pump());
    ASSERT_TRUE(playback.loaded());
    ASSERT_EQ(playback.play(), wiola::engine::CommandResult::accepted);
    const auto before = playback.snapshot();
    ASSERT_TRUE(before.playing);
    const auto occurrence = playback.playlist().current()->id();
    playback.set_repeat(wiola::engine::RepeatMode::all);

    const auto result = queue.append_resources(playback, resources({"same.wav", "tail.wav"}));
    EXPECT_TRUE(result.requested);
    EXPECT_EQ(result.queued, 2);
    EXPECT_EQ(playback.playlist().tracks().size(), 5);
    EXPECT_EQ(playback.playlist().current()->id(), occurrence);
    EXPECT_EQ(playback.playlist().position(), before.queue_position);
    EXPECT_EQ(playback.track(), before.track);
    EXPECT_EQ(playback.state(), before.state);
    EXPECT_EQ(playback.repeat(), wiola::engine::RepeatMode::all);
    EXPECT_EQ(playback.time_played(), before.time_played);
}

} // namespace
