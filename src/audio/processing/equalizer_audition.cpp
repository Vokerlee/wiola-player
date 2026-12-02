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

#include "equalizer_audition.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace wiola::audio {

std::optional<EqualizerProgram> make_band_audition(const EqualizerBand& band, pcm::StreamSpec spec,
    const EqualizerConfig& config) noexcept
{
    if (!spec.valid() || !config.valid() || !band.valid(config.max_band_gain_db) || !band.enabled ||
        band.frequency > spec.sample_rate * config.highest_band_share)
        return std::nullopt;

    const double center = band.frequency.hz();
    const double width = center / band.quality;
    // Rationalized root avoids subtractive cancellation for wide listening regions.
    const double low = 2 * center * center / (std::hypot(width, 2 * center) + width);
    const double high = low + width;
    const double ceiling = spec.sample_rate.hz() * config.highest_band_share;
    const double lower = std::max(1.0, low);
    const double upper = std::min(ceiling, high);
    if (!(lower < upper))
        return std::nullopt;

    EqualizerProgram result;
    result.count = 2;
    result.bands[0] = {.id = {1},
        .kind = FilterKind::high_pass,
        .frequency = units::Frequency{lower},
        .quality = std::numbers::sqrt2 / 2};
    result.bands[1] = {.id = {2},
        .kind = FilterKind::low_pass,
        .frequency = units::Frequency{upper},
        .quality = std::numbers::sqrt2 / 2};
    return result;
}

} // namespace wiola::audio
