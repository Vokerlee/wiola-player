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

#include "support.hpp"

namespace wiola::app::test {

TEST_F(PlayerControlTest, VolumeUsesTheExistingScaleAndBoostPolicy)
{
    PlayerControl control{playback, volume};
    EXPECT_EQ(std::get<ControlEffect>(control.set_volume(-1)),
        (ControlEffect{true, ControlDurability::saved}));
    EXPECT_EQ(control.state().volume_position, 0);

    static_cast<void>(control.set_volume(10000));
    EXPECT_EQ(control.state().volume_position, 100);

    volume.set_boosted(true);
    static_cast<void>(control.set_volume(10000));
    EXPECT_TRUE(control.state().boosted);
    EXPECT_EQ(control.state().volume_position, volume.max_position());
    EXPECT_EQ(settings.stored_volume, volume.position());

    VolumeControl restored{playback, settings};
    restored.apply_restored(settings.stored_volume, true);
    EXPECT_EQ(restored.position(), volume.position());
}

TEST_F(PlayerControlTest, FailedVolumeSaveKeepsTheEffectAndCanRetryAnUnchangedValue)
{
    PlayerControl control{playback, volume};
    settings.fail = true;
    EXPECT_EQ(std::get<ControlEffect>(control.set_volume(42)),
        (ControlEffect{true, ControlDurability::failed}));
    EXPECT_EQ(control.state().volume_position, 42);
    EXPECT_EQ(settings.stored_volume, 100);

    settings.fail = false;
    EXPECT_EQ(std::get<ControlEffect>(control.set_volume(42)),
        (ControlEffect{false, ControlDurability::saved}));
    EXPECT_EQ(settings.stored_volume, 42);
}

TEST_F(PlayerControlTest, ShutdownRejectsVolumeWithoutWritingOrChangingIt)
{
    PlayerControl control{playback, volume};
    playback.stop_accepting();
    EXPECT_EQ(std::get<ControlError>(control.set_volume(42)), ControlError::shutting_down);
    EXPECT_EQ(volume.position(), 100);
    EXPECT_EQ(settings.writes, 0);
}

} // namespace wiola::app::test
