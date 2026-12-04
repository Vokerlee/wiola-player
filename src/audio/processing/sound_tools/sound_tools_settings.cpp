/**
 * @file
 * @brief Typed listening-effect parameters and observations.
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

#include "sound_tools_settings.hpp"

#include <cmath>

namespace wiola::audio {

bool SoundToolsSettings::valid() const noexcept
{
    return std::isfinite(deesser.amount) && deesser.amount >= 0 && deesser.amount <= 1 &&
        std::isfinite(compression.amount) && compression.amount >= 0 && compression.amount <= 1 &&
        std::isfinite(deesser.frequency.hz()) &&
        deesser.frequency >= DeEsserSettings::minimum_frequency &&
        deesser.frequency <= DeEsserSettings::maximum_frequency &&
        std::isfinite(rumble.frequency.hz()) &&
        rumble.frequency >= RumbleCutSettings::minimum_frequency &&
        rumble.frequency <= RumbleCutSettings::maximum_frequency;
}

} // namespace wiola::audio
