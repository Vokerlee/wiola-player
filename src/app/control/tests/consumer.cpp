/**
 * @file
 * @brief Ordinary standard C++ consumer of the player control contract.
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

#include <wiola/app/control/player_control.hpp>

#if defined(QT_CORE_LIB) || defined(QT_GUI_LIB) || defined(QT_WIDGETS_LIB)
#error The player control contract must not depend on Qt.
#endif

// An external caller distinguishes rejection from an accepted effect with a failed save.
constexpr bool requires_save_retry(const wiola::app::ControlResult& result)
{
    const auto* effect = std::get_if<wiola::app::ControlEffect>(&result);

    return effect && effect->durability == wiola::app::ControlDurability::failed;
}

int main()
{
    using namespace wiola::app;
    const ControlResult rejected{ControlError::unavailable};
    const ControlResult applied{
        ControlEffect{true, ControlDurability::failed}
    };

    return !requires_save_retry(rejected) && requires_save_retry(applied) &&
            std::get<ControlEffect>(applied).changed
        ? 0
        : 1;
}
