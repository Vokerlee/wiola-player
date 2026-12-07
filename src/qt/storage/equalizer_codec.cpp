/**
 * @file
 * @brief Versioned channel-aware equalizer value encoding.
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

#include <QString>
#include <QVariantList>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace wiola::platform::qt {

namespace {

constexpr std::array mode_keys{"mono", "stereo", "surround", "other"};
static_assert(mode_keys.size() == audio::EqualizerSettings::mode_count);

} // namespace

QVariantMap encode_equalizer_program(const audio::EqualizerProgram& program)
{
    QVariantList bands;
    for (const auto& band : program.view()) {
        bands.push_back(QVariantMap{
            {"id",        QString::number(band.id.value)      },
            {"kind",      static_cast<int>(band.kind)         },
            {"frequency", band.frequency.hz()                 },
            {"gain",      band.gain_db                        },
            {"quality",   band.quality                        },
            {"enabled",   band.enabled                        },
            {"channel",
             band.channel ? QVariant::fromValue<qulonglong>(*band.channel)
                             : QVariant{QStringLiteral("all")}}
        });
    }
    return {
        {"version",     3                                },
        {"enabled",     program.enabled                  },
        {"independent", program.independent              },
        {"tones",
         QVariantMap{{"bass", program.tones.bass}, {"warmth", program.tones.warmth},
                {"brightness", program.tones.brightness}}},
        {"bands",       bands                            }
    };
}

std::optional<audio::EqualizerProgram> decode_equalizer_program(const QVariant& stored,
    float gain_limit)
{
    const auto object = stored.toMap();
    const int version = object.value("version").toInt();
    if ((version < 1 || version > 3) || object.value("version").toDouble() != version ||
        !object.contains("enabled") ||
        object.value("bands").metaType().id() != QMetaType::QVariantList ||
        (version >= 2 &&
            (object.value("independent").metaType().id() != QMetaType::Bool ||
                object.value("enabled").metaType().id() != QMetaType::Bool)))
        return std::nullopt;

    const auto bands = object.value("bands").toList();
    const auto limit = version == 1 ? audio::EqualizerProgram::capacity
                                    : audio::EqualizerProgram::storage_capacity;
    if (bands.size() > static_cast<qsizetype>(limit))
        return std::nullopt;

    audio::EqualizerProgram program;
    program.enabled = object.value("enabled").toBool();
    program.independent = version >= 2 && object.value("independent").toBool();
    program.count = static_cast<std::size_t>(bands.size());

    if (version >= 3) {
        if (object.value("tones").metaType().id() != QMetaType::QVariantMap)
            return std::nullopt;
        const auto tones = object.value("tones").toMap();
        std::array<float*, 3> values{&program.tones.bass, &program.tones.warmth,
            &program.tones.brightness};
        constexpr std::array keys{"bass", "warmth", "brightness"};
        for (std::size_t i = 0; i < keys.size(); ++i) {
            bool valid{};
            const auto value = tones.value(QString::fromLatin1(keys[i])).toFloat(&valid);
            if (!valid || !std::isfinite(value))
                return std::nullopt;
            *values[i] = value;
        }
    }

    for (std::size_t index = 0; index < program.count; ++index) {
        const auto band = bands[static_cast<qsizetype>(index)].toMap();
        bool id_ok{}, frequency_ok{}, gain_ok{}, quality_ok{}, kind_ok{};
        const auto id = band.value("id").toULongLong(&id_ok);
        const auto frequency = band.value("frequency").toDouble(&frequency_ok);
        const auto gain = band.value("gain").toFloat(&gain_ok);
        const auto quality = band.value("quality").toDouble(&quality_ok);
        const auto kind = band.value("kind").toInt(&kind_ok);
        if (!id_ok || !frequency_ok || !gain_ok || !quality_ok || !kind_ok ||
            !band.contains("enabled"))
            return std::nullopt;

        std::optional<std::size_t> channel;
        if (version >= 2) {
            if (!band.contains("channel") ||
                band.value("id").metaType().id() != QMetaType::QString ||
                band.value("enabled").metaType().id() != QMetaType::Bool)
                return std::nullopt;
            const auto route = band.value("channel");
            if (route.toString() != QStringLiteral("all")) {
                bool numeric{};
                const auto number = route.toULongLong(&numeric);
                if (!numeric || route.metaType().id() == QMetaType::QString ||
                    number >= audio::EqualizerProgram::max_channels ||
                    route.toDouble() != static_cast<double>(number))
                    return std::nullopt;
                channel = static_cast<std::size_t>(number);
            }
        }

        program.bands[index] = {.id = {id},
            .kind = static_cast<audio::FilterKind>(kind),
            .frequency = units::Frequency{frequency},
            .gain_db = gain,
            .quality = quality,
            .enabled = band.value("enabled").toBool(),
            .channel = channel};
    }
    return program.valid(gain_limit) ? std::optional{program} : std::nullopt;
}

QVariantMap encode_equalizer_settings(const audio::EqualizerSettings& settings)
{
    QVariantMap modes;
    for (std::size_t index = 0; index < settings.programs.size(); ++index)
        modes.insert(QString::fromLatin1(mode_keys[index]),
            encode_equalizer_program(settings.programs[index]));
    return {
        {"version",        1                       },
        {"perLayout",      settings.per_layout     },
        {"preserveVolume", settings.preserve_volume},
        {"programs",       modes                   }
    };
}

std::shared_ptr<const audio::EqualizerSettings> decode_equalizer_settings(const QVariant& stored,
    float gain_limit)
{
    const auto root = stored.toMap();
    if (root.value("version").toDouble() != 1.0 ||
        root.value("perLayout").metaType().id() != QMetaType::Bool ||
        root.value("programs").metaType().id() != QMetaType::QVariantMap)
        return {};

    const auto modes = root.value("programs").toMap();
    auto result = std::make_shared<audio::EqualizerSettings>();
    result->per_layout = root.value("perLayout").toBool();
    if (root.contains("preserveVolume")) {
        if (root.value("preserveVolume").metaType().id() != QMetaType::Bool)
            return {};
        result->preserve_volume = root.value("preserveVolume").toBool();
    }
    for (std::size_t index = 0; index < result->programs.size(); ++index) {
        const auto program =
            decode_equalizer_program(modes.value(QString::fromLatin1(mode_keys[index])),
                gain_limit);
        if (!program)
            return {};
        result->programs[index] = *program;
    }
    return result;
}

QVariantMap encode_equalizer_workspace(const app::EqualizerWorkspace& workspace)
{
    QVariantMap modes;
    for (std::size_t index = 0; index < workspace.modes.size(); ++index) {
        const auto& mode = workspace.modes[index];
        modes.insert(QString::fromLatin1(mode_keys[index]),
            QVariantMap{
                {"active", static_cast<int>(mode.active)              },
                {"a",      encode_equalizer_program(*mode.versions[0])},
                {"b",      encode_equalizer_program(*mode.versions[1])},
        });
    }
    return {
        {"version",        1                        },
        {"modes",          modes                    },
        {"preserveVolume", workspace.preserve_volume},
        {"matchLoudness",  workspace.match_loudness }
    };
}

std::shared_ptr<const app::EqualizerWorkspace> decode_equalizer_workspace(const QVariant& stored,
    float gain_limit)
{
    const auto root = stored.toMap();
    if (root.value("version").toDouble() != 1 ||
        root.value("modes").metaType().id() != QMetaType::QVariantMap)
        return {};

    auto result = std::make_shared<app::EqualizerWorkspace>();
    for (const auto& key : {"preserveVolume", "matchLoudness"})
        if (root.contains(key) && root.value(key).metaType().id() != QMetaType::Bool)
            return {};
    result->preserve_volume = root.value("preserveVolume", true).toBool();
    result->match_loudness = root.value("matchLoudness", false).toBool();
    const auto modes = root.value("modes").toMap();
    for (std::size_t index = 0; index < result->modes.size(); ++index) {
        const auto mode = modes.value(QString::fromLatin1(mode_keys[index])).toMap();
        if (!mode.contains("active") || mode.value("active").toDouble() < 0 ||
            mode.value("active").toDouble() > 1 ||
            mode.value("active").toDouble() != mode.value("active").toInt())
            return {};
        auto& comparison = result->modes[index];
        comparison.active = static_cast<std::size_t>(mode.value("active").toInt());
        for (std::size_t slot = 0; slot < comparison.versions.size(); ++slot) {
            const auto program = decode_equalizer_program(mode.value(slot ? "b" : "a"), gain_limit);
            if (!program)
                return {};
            comparison.versions[slot] = std::make_shared<const audio::EqualizerProgram>(*program);
        }
    }
    return result;
}

QVariantMap encode_equalizer_preset(const app::EqualizerPreset& preset)
{
    return {
        {"format",  QStringLiteral("wiola-eq-preset")        },
        {"version", 1                                        },
        {"id",      QString::fromStdString(preset.id.value)  },
        {"name",    QString::fromStdString(preset.name)      },
        {"mode",
         preset.mode ? QString::fromLatin1(mode_keys[static_cast<std::size_t>(*preset.mode)])
                        : QStringLiteral("any")              },
        {"program", encode_equalizer_program(*preset.program)}
    };
}

std::optional<app::EqualizerPreset> decode_equalizer_preset(const QVariant& stored,
    float gain_limit)
{
    const auto object = stored.toMap();
    if (object.value("format").toString() != QStringLiteral("wiola-eq-preset") ||
        (object.value("version").toDouble() != 1 && object.value("version").toDouble() != 2) ||
        object.value("name").metaType().id() != QMetaType::QString)
        return std::nullopt;

    const auto mode = object.value("mode").toString();
    std::optional<audio::EqualizerMode> selected;
    if (mode != QStringLiteral("any")) {
        const auto found = std::ranges::find_if(mode_keys,
            [&mode](const char* key) { return mode == QString::fromLatin1(key); });
        if (found == mode_keys.end())
            return std::nullopt;
        selected = static_cast<audio::EqualizerMode>(found - mode_keys.begin());
    }
    const auto program = decode_equalizer_program(object.value("program"), gain_limit);
    if (!program)
        return std::nullopt;
    app::EqualizerPreset preset{.name = object.value("name").toString().toStdString(),
        .mode = selected,
        .program = std::make_shared<const audio::EqualizerProgram>(*program)};
    const auto identity = object.value("id");
    if (identity.isValid() && !identity.isNull() && identity.metaType().id() != QMetaType::QString)
        return std::nullopt;
    if (object.value("version").toDouble() == 2 || !identity.toString().isEmpty()) {
        preset.id.value = identity.toString().toStdString();
        if (!preset.id.saved())
            return std::nullopt;
    }
    return preset.valid(gain_limit) ? std::optional{std::move(preset)} : std::nullopt;
}

} // namespace wiola::platform::qt
