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

#pragma once

#include <wiola/audio/equalizer_settings.hpp>

#include <array>
#include <cstddef>
#include <memory>

namespace wiola::app {

/// Immutable versions keep history cheap to copy, including full surround programs.
struct EqualizerComparison {
    std::array<std::shared_ptr<const audio::EqualizerProgram>, 2> versions;
    std::size_t active{0};

    [[nodiscard]] bool valid(float gain_limit) const noexcept;
    [[nodiscard]] const audio::EqualizerProgram& program() const noexcept;
    bool operator==(const EqualizerComparison& other) const;
};

struct EqualizerWorkspace {
    std::array<EqualizerComparison, audio::EqualizerSettings::mode_count> modes;
    bool preserve_volume{true};
    bool match_loudness{false};

    [[nodiscard]] static EqualizerWorkspace from_settings(const audio::EqualizerSettings& settings);
    [[nodiscard]] audio::EqualizerSettings effective_settings() const noexcept;
    [[nodiscard]] bool valid(float gain_limit) const noexcept;
    bool operator==(const EqualizerWorkspace&) const = default;
};

} // namespace wiola::app
