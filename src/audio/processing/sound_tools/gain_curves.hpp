/**
 * @file
 * @brief Bounded listening-effect gain laws.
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

#include <algorithm>
#include <cmath>

namespace wiola::audio {

/// Bounded attenuation only. Silence avoids log(0); neither curve adds makeup gain.
struct ListeningGainCurves {
    static double deessing_db(double peak, double amount) noexcept
    {
        const double excess = 20 * std::log10(std::max(peak, 1e-20)) + 12 + 24 * amount;
        return std::clamp(0.75 * excess, 0.0, 9 * amount);
    }

    static double compression_db(double peak, double amount) noexcept
    {
        const double excess = 20 * std::log10(std::max(peak, 1e-20)) + 12 + 12 * amount;
        const double slope = 1 - 1 / (1 + 2 * amount);
        const double knee = excess <= -3 ? 0
            : excess >= 3                ? excess
                                         : (excess + 3) * (excess + 3) / 12;
        return std::min(6.0, slope * knee);
    }
};

} // namespace wiola::audio
