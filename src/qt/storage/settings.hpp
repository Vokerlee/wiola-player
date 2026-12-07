/**
 * @file
 * @brief Typed persisted player settings and the Qt adapter that reads them.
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

#include <wiola/app/playback/equalizer_presets.hpp>
#include <wiola/app/playback/playback_settings.hpp>
#include <wiola/app/playback/queue_settings_store.hpp>
#include <wiola/app/playback/volume_scale.hpp>
#include <wiola/audio/equalizer_config.hpp>

#include <QSettings>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

namespace wiola::platform::qt {

/// Converts Qt's string-keyed storage into typed values, with defaults for invalid old data.
class QtSettingsAdapter final : public app::PlaybackSettingsWriter,
                                public app::QueueSettingsStore,
                                public app::EqualizerPresetStore {
public:
    explicit QtSettingsAdapter(QSettings& settings) noexcept;

    [[nodiscard]] bool writes_are_durable() const noexcept override { return false; }

    /// Reads slider positions, switches, and per-band decibel gains for the supplied policies.
    [[nodiscard]] app::PlayerSettings read(const app::VolumeScale& volume,
        const audio::EqualizerConfig& equalizer) const;
    [[nodiscard]] app::QueueSnapshot read_queue() const override;
    void write_queue(const app::QueueSnapshot& settings) override;
    [[nodiscard]] QByteArray read_panel_state() const;
    void write_panel_state(const QByteArray& state);
    void write_volume_position(int position) override;
    void write_boosted(bool boosted) override;
    void write_equalizer_program(const audio::EqualizerProgram& program) override;
    void write_equalizer_settings(const audio::EqualizerSettings& settings) override;
    void write_equalizer_workspace(const app::EqualizerWorkspace& workspace) override;

    [[nodiscard]] std::vector<app::EqualizerPreset> read_presets(float gain_limit) const override;
    [[nodiscard]] bool write_presets(const std::vector<app::EqualizerPreset>& presets) override;

private:
    QSettings& settings_;
};

} // namespace wiola::platform::qt
