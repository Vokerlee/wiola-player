/**
 * @file
 * @brief Bounded JSON-RPC envelopes for the local control adapter.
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

#include "preset_values.hpp"

#include <array>
#include <string_view>
#include <utility>

namespace wiola::remote {
namespace {

std::string_view mode_name(audio::EqualizerMode mode)
{
    constexpr std::array names{"mono", "stereo", "surround", "other"};
    static_assert(names.size() == static_cast<std::size_t>(audio::EqualizerMode::count));

    return names.at(static_cast<std::size_t>(mode));
}

boost::json::value genre_value(std::optional<app::EqualizerGenre> genre)
{
    if (!genre)
        return nullptr;

    constexpr std::array names{"pop", "rock", "metal", "hip_hop", "electronic", "dance", "jazz",
        "classical", "acoustic", "soul", "reggae", "ambient"};
    return names.at(static_cast<std::size_t>(*genre));
}

} // namespace

boost::json::value preset_value(const app::PresetState& state)
{
    return boost::json::object{
        {"mode",                 mode_name(state.mode)                                  },
        {"enabled",              state.enabled                                          },
        {"matched",
         state.matched ? boost::json::value{state.matched->value} : boost::json::value{}},
        {"library_revision",     std::to_string(state.library_revision)                 },
        {"identities_persisted", state.identities_persisted                             }
    };
}

boost::json::value preset_value(const app::PresetCatalog& catalog)
{
    boost::json::array presets;
    presets.reserve(catalog.presets.size());

    for (const auto& preset : catalog.presets) {
        presets.push_back(boost::json::object{
            {"id",         preset.id.value                                                  },
            {"origin",     preset.origin == app::PresetOrigin::builtin ? "builtin" : "saved"},
            {"name",       preset.name                                                      },
            {"genre",      genre_value(preset.genre)                                        },
            {"compatible", preset.compatible                                                }
        });
    }

    return boost::json::object{
        {"state",   preset_value(catalog.state)},
        {"presets", std::move(presets)         }
    };
}

} // namespace wiola::remote
