/**
 * @file
 * @brief Application-owned playback preferences and one-time restoration.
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

#pragma once

#include <app/playback/queue_settings.hpp>
#include <qt/application/session/session_preferences.hpp>
#include <wiola/app/control/player_control.hpp>
#include <wiola/app/playback/equalizer_control.hpp>
#include <wiola/app/playback/sound_tools_control.hpp>
#include <wiola/app/playback/volume_control.hpp>
#include <wiola/qt/storage/settings.hpp>
#include <wiola/qt/storage/sound_tools_store.hpp>

namespace wiola::app {

class PlaybackPreferences final {
public:
    explicit PlaybackPreferences(PlaybackService& playback);

    void bind_library(LibrarySession& library);

    [[nodiscard]] SessionPreferences& ui_session() noexcept { return ui_session_; }

    [[nodiscard]] QueueSettings& queue() noexcept { return queue_; }

    [[nodiscard]] PlayerControl& control() noexcept { return control_; }

    [[nodiscard]] VolumeControl& volume() noexcept { return volume_; }

    [[nodiscard]] EqualizerControl& equalizer() noexcept { return equalizer_; }

    [[nodiscard]] SoundToolsControl& sound_tools() noexcept { return sound_tools_; }

    [[nodiscard]] std::size_t missing_tracks() const noexcept { return missing_; }

    [[nodiscard]] bool flush();

private:
    QSettings settings_;
    platform::qt::QtSettingsAdapter settings_adapter_;
    platform::qt::QtSoundToolsStore sound_tools_store_;
    SessionPreferences ui_session_;
    QueueSettings queue_;
    VolumeControl volume_;
    EqualizerPresets equalizer_presets_;
    EqualizerControl equalizer_;
    SoundToolsControl sound_tools_;
    PlayerControl control_;
    std::size_t missing_{0};
};

} // namespace wiola::app
