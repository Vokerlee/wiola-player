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

#pragma once

#include "control_types.hpp"

#include <wiola/app/playback/equalizer_control.hpp>

namespace wiola::app {

enum class PresetOrigin {
    builtin,
    saved,
};

struct PresetSummary {
    EqualizerPresetId id;
    PresetOrigin origin{PresetOrigin::builtin};
    /// User labels are owned; builtin labels are translated by the frontend using genre.
    std::string name{};
    std::optional<EqualizerGenre> genre{};
    bool compatible{true};
};

struct PresetCatalog {
    std::vector<PresetSummary> presets{};
    PresetState state;
};

[[nodiscard]] PresetScope preset_editor_scope(const EqualizerControl& equalizer);

/// Native preset workflow. It borrows the specialized editor only through an expiring handle.
class PresetControl final {
public:
    void bind(EqualizerControl::Handle equalizer);
    [[nodiscard]] ControlResult set_enabled(bool enabled);
    [[nodiscard]] ControlQuery<PresetCatalog> catalog(std::optional<PresetScope> scope = {}) const;
    [[nodiscard]] ControlQuery<PresetState> state(std::optional<PresetScope> scope = {}) const;
    [[nodiscard]] ControlResult apply(const EqualizerPresetId& id,
        std::optional<PresetScope> scope = {});

private:
    struct CachedMatch {
        std::shared_ptr<const audio::EqualizerProgram> program{};
        PresetScope scope;
        std::size_t channels{};
        std::uint64_t revision{};
        std::optional<EqualizerPresetId> matched{};
    };

    EqualizerControl::Handle equalizer_;
    mutable std::array<CachedMatch, 2> matches_{};
};

} // namespace wiola::app
