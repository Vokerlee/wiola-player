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

#include <fakes/output.hpp>
#include <fakes/provider.hpp>
#include <wiola/app/control/player_control.hpp>
#include <wiola/app/playback/playback_service.hpp>
#include <wiola/app/playback/volume_control.hpp>

#include <gtest/gtest.h>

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
        wiola::testing::FakeMediaProvider::unavailable()};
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

} // namespace
