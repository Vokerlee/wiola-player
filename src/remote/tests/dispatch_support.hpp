/**
 * @file
 * @brief Bounded JSON-RPC envelopes for the local control adapter.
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

#include "dispatcher.hpp"

#include <app/control/tests/support.hpp>

#include <string>
#include <string_view>
#include <utility>

namespace wiola::remote::test {

class RemoteDispatch : public app::test::PlayerControlTest {
protected:
    app::PlayerControl player{playback, volume};

    boost::json::value call(std::string method, std::string_view parameters)
    {
        return call(std::move(method), boost::json::parse(parameters).as_object());
    }

    boost::json::value call(std::string method, boost::json::object parameters = {})
    {
        return boost::json::parse(dispatch(player.handle(),
            {1, std::move(method), std::move(parameters)}));
    }
};

} // namespace wiola::remote::test
