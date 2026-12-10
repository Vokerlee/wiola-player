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

#include <boost/json.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>

namespace wiola::remote {

inline constexpr unsigned protocol_version{1};
inline constexpr std::size_t maximum_request_bytes{16 * 1024};
inline constexpr std::size_t maximum_response_bytes{256 * 1024};

struct Request {
    std::uint64_t id{};
    std::string method;
    boost::json::object parameters{};
};

struct Fault {
    std::optional<std::uint64_t> id{};
    int code{};
    std::string message;
    std::optional<boost::json::value> data{};
};

// IDs are canonical decimal strings: every client language retains all 64 bits.
[[nodiscard]] std::optional<std::uint64_t> decimal_id(std::string_view value);
[[nodiscard]] std::variant<Request, Fault> decode_request(std::string_view text);
[[nodiscard]] std::string encode_fault(const Fault& fault);
[[nodiscard]] std::string encode_result(std::uint64_t id, boost::json::value result);

} // namespace wiola::remote
