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

struct PresetState {
    audio::EqualizerMode mode{audio::EqualizerMode::other};
    bool enabled{false};
    std::optional<EqualizerPresetId> matched{};
    std::uint64_t library_revision{};
    bool identities_persisted{true};
    bool operator==(const PresetState&) const = default;
};

struct PresetCatalog {
    std::vector<PresetSummary> presets{};
    PresetState state;
};

/// Native preset workflow. It borrows the specialized editor only through an expiring handle.
class PresetControl final {
public:
    void bind(EqualizerControl::Handle equalizer);
    [[nodiscard]] ControlQuery<PresetCatalog> catalog() const;
    [[nodiscard]] ControlQuery<PresetState> state() const;

private:
    EqualizerControl::Handle equalizer_;
};

} // namespace wiola::app
