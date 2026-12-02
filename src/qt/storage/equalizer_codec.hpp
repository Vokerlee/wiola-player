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
#include <wiola/app/playback/equalizer_workspace.hpp>
#include <wiola/audio/equalizer_settings.hpp>

#include <QVariantMap>

#include <memory>
#include <optional>

namespace wiola::platform::qt {

[[nodiscard]] QVariantMap encode_equalizer_program(const audio::EqualizerProgram& program);
[[nodiscard]] std::optional<audio::EqualizerProgram>
decode_equalizer_program(const QVariant& stored, float gain_limit);
[[nodiscard]] QVariantMap encode_equalizer_settings(const audio::EqualizerSettings& settings);
[[nodiscard]] std::shared_ptr<const audio::EqualizerSettings>
decode_equalizer_settings(const QVariant& stored, float gain_limit);

[[nodiscard]] QVariantMap encode_equalizer_workspace(const app::EqualizerWorkspace& workspace);
[[nodiscard]] std::shared_ptr<const app::EqualizerWorkspace>
decode_equalizer_workspace(const QVariant& stored, float gain_limit);

[[nodiscard]] QVariantMap encode_equalizer_preset(const app::EqualizerPreset& preset);
[[nodiscard]] std::optional<app::EqualizerPreset> decode_equalizer_preset(const QVariant& stored,
    float gain_limit);

} // namespace wiola::platform::qt
