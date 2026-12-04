/**
 * @file
 * @brief Owned equalizer comparison values for each audio mode.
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

#include "equalizer_workspace.hpp"

#include <algorithm>

namespace wiola::app {

bool EqualizerComparison::valid(float gain_limit) const noexcept
{
    return active < versions.size() &&
        std::ranges::all_of(
            versions, [gain_limit](const auto& slot) { return slot && slot->valid(gain_limit); }
        );
}

const audio::EqualizerProgram& EqualizerComparison::program() const noexcept
{
    return *versions[active];
}

bool EqualizerComparison::operator==(const EqualizerComparison& other) const
{
    if (active != other.active)
        return false;

    for (std::size_t index = 0; index < versions.size(); ++index) {
        if (versions[index] != other.versions[index] &&
            (!versions[index] || !other.versions[index] ||
                *versions[index] != *other.versions[index]))
            return false;
    }

    return true;
}

EqualizerWorkspace EqualizerWorkspace::from_settings(const audio::EqualizerSettings& settings)
{
    EqualizerWorkspace result;

    for (std::size_t index = 0; index < result.modes.size(); ++index) {
        auto program = std::make_shared<const audio::EqualizerProgram>(
            settings.programs[settings.per_layout ? index : 0]
        );
        result.modes[index].versions = {program, program};
    }

    return result;
}

audio::EqualizerSettings EqualizerWorkspace::effective_settings() const noexcept
{
    audio::EqualizerSettings settings;
    settings.preserve_volume = preserve_volume;

    for (std::size_t index = 0; index < modes.size(); ++index)
        settings.programs[index] = modes[index].program();

    return settings;
}

bool EqualizerWorkspace::valid(float gain_limit) const noexcept
{
    return std::ranges::all_of(modes,
        [gain_limit](const auto& mode) { return mode.valid(gain_limit); });
}

} // namespace wiola::app
