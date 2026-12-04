/**
 * @file
 * @brief Gentle tone controls independent of manual filter bands.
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

#include <cmath>
#include <cstddef>

namespace wiola::audio {

struct ToneSettings {
    static constexpr float maximum_gain{6};
    static constexpr std::size_t count{3};
    float bass{0};
    float warmth{0};
    float brightness{0};

    [[nodiscard]] bool valid(float limit = maximum_gain) const noexcept
    {
        return std::isfinite(bass) && std::isfinite(warmth) && std::isfinite(brightness) &&
            std::abs(bass) <= limit && std::abs(warmth) <= limit && std::abs(brightness) <= limit &&
            std::abs(bass) <= maximum_gain && std::abs(warmth) <= maximum_gain &&
            std::abs(brightness) <= maximum_gain;
    }

    bool operator==(const ToneSettings&) const = default;
};

} // namespace wiola::audio
