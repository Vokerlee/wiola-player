/**
 * @file
 * @brief Typed playback preferences and their persistence write port.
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

#include "equalizer_workspace.hpp"

#include <wiola/audio/equalizer_program.hpp>
#include <wiola/audio/equalizer_settings.hpp>

#include <cstddef>
#include <memory>
#include <optional>
#include <vector>

namespace wiola::app {

struct PlayerSettings {
    int volume_position{100};
    bool boosted{false};
    bool equalizer_enabled{true};
    std::vector<float> band_gains;
    std::optional<audio::EqualizerProgram> equalizer_program;
    std::shared_ptr<const audio::EqualizerSettings> equalizer_settings;
    std::shared_ptr<const EqualizerWorkspace> equalizer_workspace;
};

/// Semantic writes; the storage adapter owns key names, encoding and flush diagnostics.
class PlaybackSettingsWriter {
public:
    virtual ~PlaybackSettingsWriter() = default;

    /// Buffered adapters override this; their host owns the final flush and its diagnostics.
    [[nodiscard]] virtual bool writes_are_durable() const noexcept { return true; }

    virtual void write_volume_position(int position) = 0;
    virtual void write_boosted(bool boosted) = 0;
    virtual void write_equalizer_program(const audio::EqualizerProgram& program) = 0;
    virtual void write_equalizer_settings(const audio::EqualizerSettings& settings) = 0;

    virtual void write_equalizer_workspace(const EqualizerWorkspace& workspace)
    {
        write_equalizer_settings(workspace.effective_settings());
    }
};

} // namespace wiola::app
