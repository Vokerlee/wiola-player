/**
 * @file
 * @brief Qt persistence adapter for listening-filter settings.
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

#include <wiola/app/playback/sound_tools_store.hpp>

class QSettings;

namespace wiola::platform::qt {

/// Owns the versioned Qt representation of listening-filter settings.
class QtSoundToolsStore final : public app::SoundToolsStore {
public:
    explicit QtSoundToolsStore(QSettings& settings) noexcept;
    [[nodiscard]] audio::SoundToolsSettings read_sound_tools() const override;
    void write_sound_tools(const audio::SoundToolsSettings& settings) override;

private:
    QSettings& settings_;
};

} // namespace wiola::platform::qt
