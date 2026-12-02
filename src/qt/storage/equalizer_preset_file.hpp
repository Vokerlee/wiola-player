/**
 * @file
 * @brief Versioned equalizer value encoding shared by settings and preset files.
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

#include <QString>

#include <optional>

namespace wiola::platform::qt {

/// Portable user file boundary. Parse/size failures never alter the active EQ or library.
class EqualizerPresetFile {
public:
    static constexpr qint64 maximum_bytes{1024 * 1024};
    [[nodiscard]] static std::optional<app::EqualizerPreset> read(const QString& path,
        float gain_limit);
    [[nodiscard]] static bool write(const QString& path, const app::EqualizerPreset& preset,
        float gain_limit);
};

} // namespace wiola::platform::qt
