/**
 * @file
 * @brief Standalone consumer of the public control protocol target.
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

#include <wiola/remote/protocol.hpp>
#include <wiola/remote/reply.hpp>
#include <wiola/remote/response_array.hpp>

#include <limits>
#include <utility>

int main()
{
    const auto decoded = wiola::remote::decode_request(
        R"({"jsonrpc":"2.0","id":"18446744073709551615","method":"player.state"})"
    );
    const auto* request = std::get_if<wiola::remote::Request>(&decoded);

    if (!request || request->id != std::numeric_limits<std::uint64_t>::max() ||
        request->method != "player.state")
        return 1;

    wiola::remote::ResponseArray values;

    if (!values.append(true))
        return 1;

    const auto decoded_reply = wiola::remote::decode_reply(wiola::remote::encode_result(request->id,
        std::move(values).release()));
    const auto* result = std::get_if<wiola::remote::ReplyResult>(&decoded_reply);

    return result && result->id == request->id && result->value.is_array() &&
            result->value.as_array().size() == 1 && result->value.as_array().front() == true
        ? 0
        : 1;
}
