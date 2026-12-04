/**
 * @file
 * @brief Application control for independently retained listening filters.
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

#include "sound_tools_store.hpp"

#include <wiola/audio/sound_tools.hpp>
#include <wiola/foundation/lease.hpp>

namespace wiola::app {

/// Retains the processor independently of playback. The store owner outlives this control.
/// Audible changes remain accepted if saving throws; the caller reports that failure.
class SoundToolsControl {
public:
    SoundToolsControl(core::Lease<audio::SoundTools> processor, SoundToolsStore& store);
    [[nodiscard]] audio::SoundToolsSettings settings() const noexcept;
    [[nodiscard]] audio::SoundToolsReadings readings() noexcept;
    [[nodiscard]] bool apply(const audio::SoundToolsSettings& settings);
    [[nodiscard]] bool reset();

private:
    core::Lease<audio::SoundTools> processor_;
    SoundToolsStore& store_;
};

} // namespace wiola::app
