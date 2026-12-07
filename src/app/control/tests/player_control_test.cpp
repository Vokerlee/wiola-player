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

#include <fakes/decoder.hpp>
#include <fakes/output.hpp>
#include <fakes/provider.hpp>
#include <wiola/app/control/player_control.hpp>
#include <wiola/app/playback/playback_service.hpp>
#include <wiola/app/playback/volume_control.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <limits>
#include <thread>

namespace {

using namespace wiola;

struct Settings final : app::PlaybackSettingsWriter {
    std::size_t writes{};

    void write_volume_position(int) override { ++writes; }

    void write_boosted(bool) override { ++writes; }

    void write_equalizer_program(const audio::EqualizerProgram&) override { ++writes; }

    void write_equalizer_settings(const audio::EqualizerSettings&) override { ++writes; }
};

class PlayerControlTest : public ::testing::Test {
protected:
    app::PlaybackService playback{wiola::testing::passive_output,
        wiola::testing::FakeMediaProvider::decoder_only([](const auto&, const auto&) {
            return media::DecoderOpenResult{std::make_unique<wiola::testing::FakeDecoder>()};
        })};
    Settings settings;
    app::VolumeControl volume{playback, settings};
};

TEST_F(PlayerControlTest, ObservesTheExistingControlsWithoutWritingPreferences)
{
    app::PlayerControl control{playback, volume};
    volume.apply_restored(37, true);
    playback.set_repeat(engine::RepeatMode::track);
    playback.shuffle(true);

    const auto state = control.state();
    EXPECT_EQ(state.volume_position, volume.position());
    EXPECT_EQ(state.volume_maximum, volume.max_position());
    EXPECT_TRUE(state.boosted);
    EXPECT_TRUE(state.shuffled);
    EXPECT_TRUE(state.accepting);
    EXPECT_EQ(state.repeat, engine::RepeatMode::track);
    EXPECT_FALSE(state.playback.loaded);
    EXPECT_FALSE(state.occurrence);
    EXPECT_EQ(settings.writes, 0);
}

TEST_F(PlayerControlTest, RetainedStateIsUnaffectedByLaterQueueAndAdmissionChanges)
{
    app::PlayerControl control{playback, volume};
    playback.add({
        media::ResourceReference{"test", "one", "First"}
    });
    const auto before = control.state();
    ASSERT_TRUE(before.occurrence);
    EXPECT_EQ(before.playback.queue_position, 0);

    playback.clear();
    playback.stop_accepting();
    const auto after = control.state();
    EXPECT_FALSE(after.occurrence);
    EXPECT_FALSE(after.accepting);
    EXPECT_FALSE(after.playback.queue_position);
    EXPECT_TRUE(before.accepting);
    EXPECT_EQ(before.playback.queue_position, 0);
    EXPECT_TRUE(before.occurrence->valid());
}

TEST_F(PlayerControlTest, ClientHandlesObserveOneFacadeAndExpireBeforeCollaborators)
{
    app::PlayerControl::Handle first, second;
    {
        app::PlayerControl control{playback, volume};
        first = control.handle();
        second = first;
        EXPECT_EQ(first.get(), &control);
        EXPECT_EQ(second.get(), &control);
    }

    EXPECT_EQ(first.get(), nullptr);
    EXPECT_EQ(second.get(), nullptr);
    EXPECT_TRUE(playback.accepting());
}

bool complete_load(app::PlaybackService& playback)
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{5};
    while (playback.reading() && std::chrono::steady_clock::now() < deadline)
        std::this_thread::yield();
    if (playback.reading())
        return false;

    static_cast<void>(playback.pump());
    return playback.loaded();
}

bool load(app::PlaybackService& playback)
{
    static_cast<void>(playback.open({
        media::ResourceReference{"test", "track", "Track"}
    }));
    return complete_load(playback);
}

TEST_F(PlayerControlTest, ExplicitPlaybackStatesAreStableAndShareTheExistingTransport)
{
    app::PlayerControl control{playback, volume};
    ASSERT_TRUE(load(playback));
    const auto occurrence = control.state().occurrence;

    EXPECT_EQ(std::get<app::ControlEffect>(control.set_playback(app::PlaybackIntent::playing)),
        (app::ControlEffect{true}));
    EXPECT_TRUE(playback.playing());
    EXPECT_FALSE(
        std::get<app::ControlEffect>(control.set_playback(app::PlaybackIntent::playing)).changed
    );

    EXPECT_TRUE(
        std::get<app::ControlEffect>(control.set_playback(app::PlaybackIntent::paused)).changed
    );
    EXPECT_EQ(playback.state(), engine::PlaybackState::paused);
    EXPECT_FALSE(
        std::get<app::ControlEffect>(control.set_playback(app::PlaybackIntent::paused)).changed
    );

    EXPECT_TRUE(
        std::get<app::ControlEffect>(control.set_playback(app::PlaybackIntent::playing)).changed
    );
    EXPECT_TRUE(playback.playing());
    EXPECT_TRUE(
        std::get<app::ControlEffect>(control.set_playback(app::PlaybackIntent::stopped)).changed
    );
    EXPECT_EQ(playback.state(), engine::PlaybackState::stopped);
    EXPECT_FALSE(
        std::get<app::ControlEffect>(control.set_playback(app::PlaybackIntent::stopped)).changed
    );
    EXPECT_EQ(control.state().occurrence, occurrence);
    EXPECT_EQ(settings.writes, 0);
}

TEST_F(PlayerControlTest, RejectsUnavailableClosedAndInvalidStateRequests)
{
    app::PlayerControl control{playback, volume};
    EXPECT_EQ(std::get<app::ControlError>(control.set_playback(app::PlaybackIntent::playing)),
        app::ControlError::unavailable);
    ASSERT_TRUE(load(playback));

    EXPECT_EQ(
        std::get<app::ControlError>(control.set_playback(static_cast<app::PlaybackIntent>(-1))),
        app::ControlError::invalid_argument
    );
    playback.stop_accepting();
    EXPECT_EQ(std::get<app::ControlError>(control.set_playback(app::PlaybackIntent::playing)),
        app::ControlError::shutting_down);
    EXPECT_FALSE(playback.playing());
}

TEST_F(PlayerControlTest, AnOutputFailureAfterAcceptedStartIsVisibleInSubsequentState)
{
    app::PlaybackService refused{[](audio::Source&) {
                                     auto output = std::make_unique<wiola::testing::FakeOutput>();
                                     output->refuse_starts();
                                     return output;
                                 },
        wiola::testing::FakeMediaProvider::decoder_only([](const auto&, const auto&) {
            return media::DecoderOpenResult{std::make_unique<wiola::testing::FakeDecoder>()};
        })};
    app::VolumeControl listener_volume{refused, settings};
    app::PlayerControl control{refused, listener_volume};
    ASSERT_TRUE(load(refused));

    const auto request = control.set_playback(app::PlaybackIntent::playing);
    ASSERT_TRUE(std::holds_alternative<app::ControlEffect>(request));

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{5};
    while (refused.state() != engine::PlaybackState::faulted &&
        std::chrono::steady_clock::now() < deadline)
        std::this_thread::yield();
    EXPECT_EQ(control.state().playback.state, engine::PlaybackState::faulted);
    EXPECT_FALSE(control.state().playback.playing);
}

TEST_F(PlayerControlTest, NavigationKeepsDuplicateOccurrencesAndExistingRepeatBoundaries)
{
    app::PlayerControl control{playback, volume};
    const media::ResourceReference same{"test", "same", "Same"};
    playback.add({
        same, same, media::ResourceReference{"test", "last", "Last"}
    });
    const auto first = playback.playlist().tracks()[0].id();
    const auto duplicate = playback.playlist().tracks()[1].id();
    const auto last = playback.playlist().tracks()[2].id();

    EXPECT_TRUE(std::get<app::ControlEffect>(control.skip(app::TrackDirection::next)).changed);
    EXPECT_EQ(control.state().occurrence, duplicate);
    EXPECT_TRUE(std::get<app::ControlEffect>(control.skip(app::TrackDirection::previous)).changed);
    EXPECT_EQ(control.state().occurrence, first);

    playback.set_repeat(engine::RepeatMode::track);
    EXPECT_TRUE(std::get<app::ControlEffect>(control.skip(app::TrackDirection::next)).changed);
    EXPECT_EQ(control.state().occurrence, first);

    playback.set_repeat(engine::RepeatMode::all);
    EXPECT_TRUE(std::get<app::ControlEffect>(control.skip(app::TrackDirection::previous)).changed);
    EXPECT_EQ(control.state().occurrence, last);

    playback.set_repeat(engine::RepeatMode::none);
    EXPECT_EQ(std::get<app::ControlError>(control.skip(app::TrackDirection::next)),
        app::ControlError::unavailable);
    EXPECT_EQ(control.state().occurrence, last);
    EXPECT_EQ(settings.writes, 0);
}

TEST_F(PlayerControlTest, NavigationRejectsEmptyInvalidAndClosedRequests)
{
    app::PlayerControl control{playback, volume};
    EXPECT_EQ(std::get<app::ControlError>(control.skip(app::TrackDirection::next)),
        app::ControlError::unavailable);
    EXPECT_EQ(std::get<app::ControlError>(control.skip(static_cast<app::TrackDirection>(-1))),
        app::ControlError::invalid_argument);

    playback.stop_accepting();
    EXPECT_EQ(std::get<app::ControlError>(control.skip(app::TrackDirection::previous)),
        app::ControlError::shutting_down);
    EXPECT_FALSE(control.state().occurrence);
}

TEST_F(PlayerControlTest, SeeksUseTheInstalledLoadIdentityAndBoundRelativeOffsets)
{
    app::PlayerControl control{playback, volume};
    ASSERT_TRUE(load(playback));
    const auto source = control.state().playback;
    ASSERT_TRUE(source.identity);
    ASSERT_TRUE(source.identity->valid());
    ASSERT_TRUE(source.total_time);
    const auto halfway = *source.total_time * .5;

    EXPECT_TRUE(std::get<app::ControlEffect>(control.seek({*source.identity, halfway})).changed);
    EXPECT_NEAR(playback.time_played().seconds(), halfway.seconds(), 1e-4);
    EXPECT_FALSE(
        std::get<app::ControlEffect>(control.seek({*source.identity, playback.time_played()}))
            .changed
    );

    playback.add({
        media::ResourceReference{"test", "tail", "Tail"}
    });
    EXPECT_TRUE(std::get<app::ControlEffect>(control.seek({*source.identity, -*source.total_time,
                                                 app::SeekMode::relative}))
            .changed);
    EXPECT_EQ(playback.time_played(), units::Time{});
    EXPECT_TRUE(std::get<app::ControlEffect>(control.seek({*source.identity, *source.total_time * 2,
                                                 app::SeekMode::relative}))
            .changed);
    EXPECT_NEAR(playback.time_played().seconds(), source.total_time->seconds(), 1e-4);
    EXPECT_EQ(settings.writes, 0);
}

TEST_F(PlayerControlTest, RejectsInvalidAndStaleSeeksEvenWhenTheOccurrenceIsReplayed)
{
    app::PlayerControl control{playback, volume};
    ASSERT_TRUE(load(playback));
    const auto source = control.state().playback;
    ASSERT_TRUE(source.identity);

    for (const auto position : {units::Time{-1}, *source.total_time * 2,
             units::Time{std::numeric_limits<double>::infinity()}})
        EXPECT_EQ(std::get<app::ControlError>(control.seek({*source.identity, position})),
            app::ControlError::invalid_argument);
    EXPECT_EQ(std::get<app::ControlError>(control.seek({{}, units::Time{}})),
        app::ControlError::invalid_argument);
    EXPECT_EQ(std::get<app::ControlError>(control.seek({*source.identity, units::Time{},
                  static_cast<app::SeekMode>(-1)})),
        app::ControlError::invalid_argument);

    ASSERT_TRUE(playback.play_track(0));
    ASSERT_TRUE(complete_load(playback));
    const auto reloaded = control.state().playback;
    ASSERT_TRUE(reloaded.identity);
    EXPECT_EQ(reloaded.identity->occurrence, source.identity->occurrence);
    EXPECT_NE(reloaded.identity->generation, source.identity->generation);
    EXPECT_EQ(std::get<app::ControlError>(control.seek({*source.identity, units::Time{}})),
        app::ControlError::stale_target);

    playback.stop_accepting();
    EXPECT_EQ(std::get<app::ControlError>(control.seek({*reloaded.identity, units::Time{}})),
        app::ControlError::shutting_down);
}

TEST_F(PlayerControlTest, AnUnavailableReplacementKeepsTheLoadedSeekTargetDistinctFromSelection)
{
    app::PlaybackService player{wiola::testing::passive_output,
        wiola::testing::FakeMediaProvider::decoder_only([](const auto& resource, const auto&) {
            if (resource.key() == "bad")
                return media::DecoderOpenResult{media::unexpected{media::Error{
                    media::ErrorCategory::unreadable, "controlled unavailable replacement"}}};
            return media::DecoderOpenResult{std::make_unique<wiola::testing::FakeDecoder>()};
        })};
    app::VolumeControl listener{player, settings};
    app::PlayerControl control{player, listener};
    ASSERT_TRUE(load(player));
    const auto original = control.state().playback;
    ASSERT_TRUE(original.identity);

    player.add({
        media::ResourceReference{"test", "bad", "Unavailable"}
    });
    ASSERT_TRUE(player.play_track(1));
    ASSERT_TRUE(complete_load(player));
    const auto state = control.state();
    EXPECT_EQ(state.playback.identity, original.identity);
    EXPECT_NE(state.occurrence, original.identity->occurrence);
    EXPECT_TRUE(std::holds_alternative<app::ControlEffect>(control.seek({*original.identity,
        *original.total_time * .5})));
}

TEST_F(PlayerControlTest, BoundedSeekingRejectsUnknownDurationsAndNonseekableStreams)
{
    for (const bool seekable : {false, true}) {
        app::PlaybackService player{wiola::testing::passive_output,
            wiola::testing::FakeMediaProvider::decoder_only([seekable](const auto&, const auto&) {
                return media::DecoderOpenResult{std::make_unique<wiola::testing::FakeDecoder>(
                    media::DecoderStreamInfo{.spec = {},
                        .length = std::nullopt,
                        .seekable = seekable}
                )};
            })};
        app::VolumeControl listener{player, settings};
        app::PlayerControl control{player, listener};
        EXPECT_EQ(std::get<app::ControlError>(control.seek({
                      {engine::QueueEntryId{1}, 1},
                      units::Time{}
        })),
            app::ControlError::unavailable);
        ASSERT_TRUE(load(player));
        const auto source = control.state().playback;
        ASSERT_TRUE(source.identity);
        EXPECT_EQ(std::get<app::ControlError>(control.seek({*source.identity, units::Time{}})),
            app::ControlError::unavailable);
    }
}

} // namespace
