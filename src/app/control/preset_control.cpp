/**
 * @file
 * @brief Application-owned control facade and owned listener state.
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

#include "preset_control.hpp"

#include <algorithm>

namespace wiola::app {
namespace {

bool same_sound(const audio::EqualizerProgram& left, const audio::EqualizerProgram& right)
{
    return left.independent == right.independent && left.tones == right.tones &&
        std::ranges::equal(left.view(), right.view());
}

std::optional<EqualizerPresetId> matching_preset(const EqualizerControl& equalizer)
{
    const auto& comparison =
        equalizer.workspace().modes[static_cast<std::size_t>(equalizer.mode())];
    const auto& program = comparison.program();
    if (const auto* saved = equalizer.presets())
        for (const auto& preset : saved->values())
            if (preset.supports(equalizer.mode()) && same_sound(*preset.program, program))
                return preset.id;

    // Saved library order wins identical sounds, then the stable builtin catalog order.
    if (!program.independent) {
        if (program.count == 0)
            return EqualizerPresetId{"builtin:flat"};
        for (const auto& builtin : builtin_equalizer_presets()) {
            if (!builtin.genre)
                continue;
            const auto curves = genre_equalizer_presets();
            const auto found =
                std::ranges::find(curves, *builtin.genre, &GenreEqualizerPreset::genre);
            if (found->matches(program))
                return builtin.id;
        }
    }
    return std::nullopt;
}

} // namespace

void PresetControl::bind(EqualizerControl::Handle equalizer)
{
    equalizer_ = std::move(equalizer);
}

ControlQuery<PresetState> PresetControl::state() const
{
    const auto* equalizer = equalizer_.get();
    if (!equalizer)
        return ControlError::unavailable;
    const auto* saved = equalizer->presets();
    return PresetState{.mode = equalizer->mode(),
        .enabled = equalizer->enabled(),
        .matched = matching_preset(*equalizer),
        .library_revision = saved ? saved->revision() : 0,
        .identities_persisted = !saved || saved->identities_persisted()};
}

ControlQuery<PresetCatalog> PresetControl::catalog() const
{
    auto observed = state();
    if (const auto* error = std::get_if<ControlError>(&observed))
        return *error;
    PresetCatalog result{.state = std::get<PresetState>(std::move(observed))};
    result.presets.reserve(builtin_equalizer_presets().size() + EqualizerPresets::capacity);
    for (const auto& builtin : builtin_equalizer_presets())
        result.presets.push_back({.id = builtin.id, .genre = builtin.genre});
    if (const auto* saved = equalizer_.get()->presets())
        for (const auto& preset : saved->values())
            result.presets.push_back({.id = preset.id,
                .origin = PresetOrigin::saved,
                .name = preset.name,
                .compatible = preset.supports(result.state.mode)});
    return result;
}

} // namespace wiola::app
