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

#include "player_control.hpp"

#include <wiola/app/playback/playback_service.hpp>
#include <wiola/app/playback/volume_control.hpp>

namespace wiola::app {

PlayerControl::PlayerControl(PlaybackService& playback, VolumeControl& volume)
    : playback_{playback}
    , volume_{volume}
{
}

void PlayerControl::check_owner() const noexcept
{
    static_cast<void>(lifetime_.observe().get());
}

PlayerControlState PlayerControl::state() const
{
    check_owner();
    const auto* current = playback_.playlist().current();

    return {.playback = playback_.snapshot(),
        .occurrence = current ? std::optional{current->id()} : std::nullopt,
        .repeat = playback_.repeat(),
        .volume_position = volume_.position(),
        .volume_maximum = volume_.max_position(),
        .shuffled = playback_.shuffled(),
        .boosted = volume_.boosted(),
        .accepting = playback_.accepting()};
}

} // namespace wiola::app
