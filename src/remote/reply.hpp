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

#include "protocol.hpp"

namespace wiola::remote {

struct ReplyResult {
    std::uint64_t id{};
    boost::json::value value;
};

struct Notification {
    std::string method;
    boost::json::object parameters;
};

/// A broken wire message is different from a valid server rejection.
enum class ReplyProblem {
    byte_limit,
    invalid_json,
    invalid_envelope,
};

using DecodedReply = std::variant<ReplyResult, Fault, Notification, ReplyProblem>;

/// Results own their data. Additive response fields are ignored for version-one evolution.
[[nodiscard]] DecodedReply decode_reply(std::string_view text);

} // namespace wiola::remote
