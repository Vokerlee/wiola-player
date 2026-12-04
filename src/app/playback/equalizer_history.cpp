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

#include "equalizer_history.hpp"

#include <utility>

namespace wiola::app {

EqualizerHistory::EqualizerHistory(EqualizerWorkspace workspace)
    : workspace_{std::move(workspace)}
{
}

const EqualizerWorkspace& EqualizerHistory::workspace() const noexcept
{
    return workspace_;
}

void EqualizerHistory::record(std::size_t index, EqualizerComparison before)
{
    auto& history = timelines_[index];
    history.past.push_back(std::move(before));

    if (history.past.size() > capacity)
        history.past.erase(history.past.begin());

    history.future.clear();
}

void EqualizerHistory::set_options(bool preserve, bool match) noexcept
{
    workspace_.preserve_volume = preserve;
    workspace_.match_loudness = match;
}

void EqualizerHistory::replace(audio::EqualizerMode mode, EqualizerComparison comparison)
{
    const auto index = static_cast<std::size_t>(mode);
    if (workspace_.modes[index] == comparison)
        return;

    if (gesture_mode_ && *gesture_mode_ != mode)
        finish();

    if (!gesture_mode_)
        record(index, workspace_.modes[index]);

    workspace_.modes[index] = std::move(comparison);
}

void EqualizerHistory::begin(audio::EqualizerMode mode)
{
    finish();
    gesture_mode_ = mode;
    gesture_before_ = workspace_.modes[static_cast<std::size_t>(mode)];
}

bool EqualizerHistory::finish()
{
    if (!gesture_mode_)
        return false;

    const auto index = static_cast<std::size_t>(*gesture_mode_);
    const bool changed = workspace_.modes[index] != gesture_before_;
    if (changed)
        record(index, gesture_before_);

    gesture_mode_.reset();
    gesture_before_ = {};
    return changed;
}

bool EqualizerHistory::grouped() const noexcept
{
    return gesture_mode_.has_value();
}

bool EqualizerHistory::can_undo(audio::EqualizerMode mode) const noexcept
{
    return !timelines_[static_cast<std::size_t>(mode)].past.empty() ||
        (gesture_mode_ == mode &&
            workspace_.modes[static_cast<std::size_t>(mode)] != gesture_before_);
}

bool EqualizerHistory::can_redo(audio::EqualizerMode mode) const noexcept
{
    return !gesture_mode_ && !timelines_[static_cast<std::size_t>(mode)].future.empty();
}

bool EqualizerHistory::undo(audio::EqualizerMode mode)
{
    finish();
    const auto index = static_cast<std::size_t>(mode);
    auto& history = timelines_[index];
    if (history.past.empty())
        return false;

    history.future.push_back(workspace_.modes[index]);
    workspace_.modes[index] = history.past.back();
    history.past.pop_back();
    return true;
}

bool EqualizerHistory::redo(audio::EqualizerMode mode)
{
    finish();
    const auto index = static_cast<std::size_t>(mode);
    auto& history = timelines_[index];
    if (history.future.empty())
        return false;

    history.past.push_back(workspace_.modes[index]);
    workspace_.modes[index] = history.future.back();
    history.future.pop_back();
    return true;
}

} // namespace wiola::app
