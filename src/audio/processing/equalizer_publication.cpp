/**
 * @file
 * @brief Bounded publication of immutable equalizer banks.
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

#include "equalizer_publication.hpp"

namespace wiola::audio {

void EqualizerPublication::publish(const Bank& bank) noexcept
{
    banks_.publish(bank);
}

const EqualizerPublication::Bank& EqualizerPublication::acquire() noexcept
{
    return banks_.acquire();
}

} // namespace wiola::audio
