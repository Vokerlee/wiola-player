/**
 * @file
 * @brief Versioned conversion of listening-filter settings.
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

#include "sound_tools_store.hpp"

#include <QSettings>
#include <QVariantMap>

#include <array>
#include <limits>
#include <stdexcept>

namespace wiola::platform::qt {
namespace {

constexpr auto settings_key = "sound-tools/settings";

} // namespace

QtSoundToolsStore::QtSoundToolsStore(QSettings& settings) noexcept
    : settings_{settings}
{
}

audio::SoundToolsSettings QtSoundToolsStore::read_sound_tools() const
{
    const auto stored = settings_.value(settings_key).toMap();
    if (stored.value("version").toDouble() != 1)
        return {};

    audio::SoundToolsSettings result;
    const std::array switches{&result.enabled, &result.deesser.enabled, &result.compression.enabled,
        &result.rumble.enabled};
    constexpr std::array names{"enabled", "deesser", "compression", "rumble"};
    for (std::size_t index = 0; index < names.size(); ++index) {
        const auto value = stored.value(QString::fromLatin1(names[index]));
        if (value.metaType().id() != QMetaType::Bool)
            return {};
        *switches[index] = value.toBool();
    }

    bool valid{};
    const auto number = [&](const char* key) {
        const auto value = stored.value(QString::fromLatin1(key)).toDouble(&valid);
        return valid ? value : std::numeric_limits<double>::quiet_NaN();
    };
    result.deesser.amount = static_cast<float>(number("deesser-amount"));
    result.deesser.frequency = units::Frequency{number("deesser-frequency")};
    result.compression.amount = static_cast<float>(number("compression-amount"));
    result.rumble.frequency = units::Frequency{number("rumble-frequency")};
    return result.valid() ? result : audio::SoundToolsSettings{};
}

void QtSoundToolsStore::write_sound_tools(const audio::SoundToolsSettings& value)
{
    if (!value.valid())
        throw std::invalid_argument{"invalid listening filter settings"};

    settings_.setValue(settings_key,
        QVariantMap{
            {"version",            1                           },
            {"enabled",            value.enabled               },
            {"deesser",            value.deesser.enabled       },
            {"deesser-amount",     value.deesser.amount        },
            {"deesser-frequency",  value.deesser.frequency.hz()},
            {"compression",        value.compression.enabled   },
            {"compression-amount", value.compression.amount    },
            {"rumble",             value.rumble.enabled        },
            {"rumble-frequency",   value.rumble.frequency.hz() }
    });
}

} // namespace wiola::platform::qt
