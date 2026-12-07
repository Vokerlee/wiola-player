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
#include <exception>

namespace wiola::app {
namespace {

bool same_sound(const audio::EqualizerProgram& left, const audio::EqualizerProgram& right)
{
    return left.independent == right.independent && left.tones == right.tones &&
        std::ranges::equal(left.view(), right.view());
}

bool matching_route(const audio::EqualizerProgram& program, std::optional<std::size_t> channel,
    const GenreEqualizerPreset* curve)
{
    std::size_t index{};
    for (auto band : program.view()) {
        if (band.channel != channel)
            continue;
        if (!curve || index == curve->bands.size())
            return false;
        band.channel.reset();
        if (band != curve->bands[index++])
            return false;
    }
    return index == (curve ? curve->bands.size() : 0);
}

std::optional<EqualizerPresetId> matching_preset(const EqualizerControl& equalizer,
    const PresetScope& scope)
{
    const auto& comparison = equalizer.workspace().modes[static_cast<std::size_t>(scope.mode)];
    const auto& program = comparison.program();
    if (const auto* saved = equalizer.presets())
        for (const auto& preset : saved->values())
            if (preset.supports(scope.mode) && same_sound(*preset.program, program))
                return preset.id;

    for (const auto& builtin : builtin_equalizer_presets()) {
        const GenreEqualizerPreset* curve{};
        if (builtin.genre) {
            const auto curves = genre_equalizer_presets();
            curve = &*std::ranges::find(curves, *builtin.genre, &GenreEqualizerPreset::genre);
        }
        if (const auto* route = std::get_if<EqualizerRoute>(&scope.target)) {
            if (matching_route(program, route->channel, curve))
                return builtin.id;
        } else if (!program.independent) {
            if (matching_route(program, std::nullopt, curve))
                return builtin.id;
        } else {
            bool matches = true;
            for (std::size_t channel = 0; channel < std::min(equalizer.stream_spec().num_channels,
                                                        audio::EqualizerProgram::max_channels);
                ++channel)
                matches = matches && matching_route(program, channel, curve);
            if (matches)
                return builtin.id;
        }
    }
    return std::nullopt;
}

std::optional<ControlError> validate_scope(const EqualizerControl& equalizer,
    const PresetScope& scope)
{
    if (static_cast<std::size_t>(scope.mode) >= audio::EqualizerSettings::mode_count ||
        scope.comparison >= 2)
        return ControlError::invalid_argument;
    if (scope.mode != equalizer.mode())
        return ControlError::incompatible_mode;
    if (scope.comparison != equalizer.comparison_slot())
        return ControlError::stale_target;
    if (const auto* route = std::get_if<EqualizerRoute>(&scope.target)) {
        if (route->channel && *route->channel >= equalizer.stream_spec().num_channels)
            return ControlError::invalid_argument;
        if (route->channel.has_value() != equalizer.independent())
            return ControlError::stale_target;
    }
    return std::nullopt;
}

ControlResult commit_preset(EqualizerControl::Handle alive, PresetScope scope,
    audio::EqualizerProgram candidate)
{
    auto* equalizer = alive.get();
    const auto before = equalizer->workspace()
                            .modes[static_cast<std::size_t>(scope.mode)]
                            .versions[scope.comparison];
    const bool auditioning = equalizer->auditioning();
    equalizer->end_audition();
    if (candidate == *before)
        return ControlEffect{auditioning};
    try {
        equalizer->finish_edit();
    } catch (const std::exception&) {
        return ControlEffect{auditioning, ControlDurability::failed};
    }
    equalizer = alive.get();
    if (!equalizer)
        return ControlError::shutting_down;
    if (const auto error = validate_scope(*equalizer, scope))
        return *error;
    if (equalizer->workspace()
            .modes[static_cast<std::size_t>(scope.mode)]
            .versions[scope.comparison] != before)
        return ControlError::stale_target;

    const auto durability =
        equalizer->writes_are_durable() ? ControlDurability::saved : ControlDurability::pending;
    try {
        if (!equalizer->load_preset(candidate))
            return ControlError::unavailable;
    } catch (const std::exception&) {
        // The editor retains the accepted audible version before writing preferences.
        const auto* owner = alive.get();
        const bool changed = !owner ||
            owner->workspace()
                    .modes[static_cast<std::size_t>(scope.mode)]
                    .versions[scope.comparison] != before;
        return ControlEffect{changed, ControlDurability::failed};
    }
    return ControlEffect{true, durability};
}

} // namespace

PresetScope preset_editor_scope(const EqualizerControl& equalizer)
{
    return {.mode = equalizer.mode(),
        .comparison = equalizer.comparison_slot(),
        .target = EqualizerRoute{
            equalizer.independent() ? std::optional{equalizer.channel()} : std::nullopt}};
}

ControlResult PresetControl::apply(const EqualizerPresetId& id,
    std::optional<PresetScope> requested)
{
    const auto alive = equalizer_;
    const auto* equalizer = alive.get();
    if (!equalizer)
        return ControlError::unavailable;
    const PresetScope scope = requested.value_or(PresetScope{.mode = equalizer->mode(),
        .comparison = equalizer->comparison_slot()});
    if (const auto error = validate_scope(*equalizer, scope))
        return *error;
    const auto* builtin = builtin_equalizer_preset(id);
    if (!builtin) {
        const auto* library = equalizer->presets();
        const auto* preset = library ? library->find(id) : nullptr;
        if (!preset)
            return ControlError::not_found;
        if (!preset->supports(equalizer->mode()))
            return ControlError::incompatible_mode;
        auto candidate = *preset->program;
        // Bypass is a separate listener choice, never an implicit side effect of selection.
        candidate.enabled = equalizer->enabled();
        return commit_preset(alive, scope, std::move(candidate));
    }
    const auto& original =
        equalizer->workspace().modes[static_cast<std::size_t>(scope.mode)].program();
    auto candidate = original;
    candidate.bands = {};
    candidate.count = 0;
    const auto* route = std::get_if<EqualizerRoute>(&scope.target);
    if (route)
        for (const auto& band : original.view())
            if (band.channel != route->channel)
                candidate.bands[candidate.count++] = band;

    if (builtin->genre) {
        const auto curves = genre_equalizer_presets();
        const auto curve = std::ranges::find(curves, *builtin->genre, &GenreEqualizerPreset::genre);
        const auto append = [&](std::optional<std::size_t> channel) {
            for (auto band : curve->bands) {
                band.channel = channel;
                candidate.bands[candidate.count++] = band;
            }
        };
        if (route) {
            append(route->channel);
        } else {
            append(std::nullopt);
            // Include the linked base so toggling channel mode keeps the same authored curve.
            if (original.independent)
                for (std::size_t channel = 0;
                    channel < std::min(equalizer->stream_spec().num_channels,
                                  audio::EqualizerProgram::max_channels);
                    ++channel)
                    append(channel);
        }
    }
    return commit_preset(alive, scope, std::move(candidate));
}

ControlResult PresetControl::set_enabled(bool enabled)
{
    const auto alive = equalizer_;
    const auto* equalizer = alive.get();
    if (!equalizer)
        return ControlError::unavailable;
    const PresetScope scope{.mode = equalizer->mode(), .comparison = equalizer->comparison_slot()};
    auto program = equalizer->workspace().modes[static_cast<std::size_t>(scope.mode)].program();
    program.enabled = enabled;
    return commit_preset(alive, scope, std::move(program));
}

void PresetControl::bind(EqualizerControl::Handle equalizer)
{
    equalizer_ = std::move(equalizer);
    matches_ = {};
}

ControlQuery<PresetState> PresetControl::state(std::optional<PresetScope> requested) const
{
    const auto* equalizer = equalizer_.get();
    if (!equalizer)
        return ControlError::unavailable;
    const PresetScope scope = requested.value_or(PresetScope{.mode = equalizer->mode(),
        .comparison = equalizer->comparison_slot()});
    if (const auto error = validate_scope(*equalizer, scope))
        return *error;
    const auto* saved = equalizer->presets();
    const auto revision = saved ? saved->revision() : 0;
    const auto channels = equalizer->stream_spec().num_channels;
    const auto& comparison = equalizer->workspace().modes[static_cast<std::size_t>(scope.mode)];
    const auto& program = comparison.versions[scope.comparison];
    auto& cache = matches_[std::holds_alternative<WholeOutput>(scope.target) ? 0 : 1];
    if (cache.program != program || cache.scope != scope || cache.revision != revision ||
        cache.channels != channels) {
        cache = {.program = program,
            .scope = scope,
            .channels = channels,
            .revision = revision,
            .matched = matching_preset(*equalizer, scope)};
    }
    return PresetState{.mode = scope.mode,
        .enabled = program->enabled,
        .matched = cache.matched,
        .library_revision = revision,
        .identities_persisted = !saved || saved->identities_persisted()};
}

ControlQuery<PresetCatalog> PresetControl::catalog(std::optional<PresetScope> scope) const
{
    auto observed = state(scope);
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
