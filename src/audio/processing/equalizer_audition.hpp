/**
 * @file
 * @brief Temporary frequency-region listening programs.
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

#include "equalizer_program.hpp"

#include <wiola/media/stream_spec.hpp>

#include <optional>

namespace wiola::audio {

/// A temporary, unity-gain high/low-pass listening window around a band's center and Q.
/// It isolates the raw frequency region on all channels without mutating authored settings.
[[nodiscard]] std::optional<EqualizerProgram> make_band_audition(const EqualizerBand& band,
    pcm::StreamSpec spec, const EqualizerConfig& config) noexcept;

} // namespace wiola::audio
