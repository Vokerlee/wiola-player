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

#include "equalizer_codec.hpp"
#include "equalizer_preset_file.hpp"

#include <QFile>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSaveFile>

namespace wiola::platform::qt {

std::optional<app::EqualizerPreset> EqualizerPresetFile::read(const QString& path, float gain_limit)
{
    QFile file{path};
    if (!file.open(QIODevice::ReadOnly) || file.size() > maximum_bytes)
        return std::nullopt;

    const auto data = file.read(maximum_bytes + 1);
    if (file.error() != QFileDevice::NoError || data.size() > maximum_bytes)
        return std::nullopt;
    QJsonParseError error;
    const auto json = QJsonDocument::fromJson(data, &error);
    if (error.error != QJsonParseError::NoError || !json.isObject())
        return std::nullopt;
    return decode_equalizer_preset(json.toVariant(), gain_limit);
}

bool EqualizerPresetFile::write(const QString& path, const app::EqualizerPreset& preset,
    float gain_limit)
{
    if (!preset.valid(gain_limit))
        return false;

    const auto data = QJsonDocument::fromVariant(encode_equalizer_preset(preset)).toJson();
    QSaveFile file{path};
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.commit();
}

} // namespace wiola::platform::qt
