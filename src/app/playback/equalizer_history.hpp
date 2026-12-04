/**
 * @file
 * @brief Bounded per-mode equalizer edit history.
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

#include "equalizer_workspace.hpp"

#include <array>
#include <cstddef>
#include <optional>
#include <vector>

namespace wiola::app {

/// Session-only, bounded history per stream mode. A graph gesture is one undo step.
/// Mutate a proposed copy before applying its settings to audio; rejected edits never enter
/// history.
class EqualizerHistory {
public:
    static constexpr std::size_t capacity{64};

    explicit EqualizerHistory(EqualizerWorkspace workspace);
    [[nodiscard]] const EqualizerWorkspace& workspace() const noexcept;
    void replace(audio::EqualizerMode mode, EqualizerComparison comparison);
    void set_options(bool preserve, bool match) noexcept;
    void begin(audio::EqualizerMode mode);
    /// Returns true only when the gesture committed an actual change.
    bool finish();
    [[nodiscard]] bool grouped() const noexcept;
    [[nodiscard]] bool can_undo(audio::EqualizerMode mode) const noexcept;
    [[nodiscard]] bool can_redo(audio::EqualizerMode mode) const noexcept;
    bool undo(audio::EqualizerMode mode);
    bool redo(audio::EqualizerMode mode);

private:
    struct Timeline {
        std::vector<EqualizerComparison> past;
        std::vector<EqualizerComparison> future;
    };

    void record(std::size_t index, EqualizerComparison before);

    EqualizerWorkspace workspace_;
    std::array<Timeline, audio::EqualizerSettings::mode_count> timelines_;
    std::optional<audio::EqualizerMode> gesture_mode_;
    EqualizerComparison gesture_before_;
};

} // namespace wiola::app
