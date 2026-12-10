/**
 * @file
 * @brief Strict local JSON-RPC envelope parsing and response encoding.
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

#include "protocol.hpp"

#include <charconv>
#include <system_error>
#include <utility>

namespace wiola::remote {

std::optional<std::uint64_t> decimal_id(std::string_view value)
{
    if (value.empty() || value.size() > 20 || (value.size() > 1 && value.front() == '0'))
        return std::nullopt;

    std::uint64_t result{};
    const auto parsed = std::from_chars(value.data(), value.data() + value.size(), result);
    if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size())
        return std::nullopt;

    return result;
}

std::variant<Request, Fault> decode_request(std::string_view text)
{
    if (text.size() > maximum_request_bytes)
        return Fault{{}, -32600, "Request exceeds the byte limit"};

    boost::system::error_code error;
    boost::json::parse_options options;
    options.max_depth = 16;
    auto parsed = boost::json::parse(text, error, {}, options);
    if (error)
        return Fault{{}, -32700, "Invalid JSON"};

    const auto* object = parsed.if_object();
    if (!object)
        return Fault{{}, -32600, "One request object is required"};

    const auto* id = object->if_contains("id");
    const auto request_id = id && id->is_string() ? decimal_id(id->as_string()) : std::nullopt;
    if (!request_id)
        return Fault{{}, -32600, "A decimal string request ID is required"};

    const auto* version = object->if_contains("jsonrpc");
    const auto* method = object->if_contains("method");
    const auto* parameters = object->if_contains("params");
    if (!version || !version->is_string() || version->as_string() != "2.0" || !method ||
        !method->is_string() || method->as_string().empty() || method->as_string().size() > 64 ||
        (parameters && !parameters->is_object()))
        return Fault{request_id, -32600, "Invalid JSON-RPC envelope"};

    for (const auto& member : *object) {
        if (member.key() != "jsonrpc" && member.key() != "id" && member.key() != "method" &&
            member.key() != "params")
            return Fault{request_id, -32600, "Unknown envelope member"};
    }

    const std::string name{method->as_string()};
    if ((*request_id == 0) != (name == "session.open"))
        return Fault{request_id, -32600, "ID zero is reserved for session.open"};

    return Request{*request_id, name, parameters ? parameters->as_object() : boost::json::object{}};
}

std::string encode_fault(const Fault& fault)
{
    boost::json::object error{
        {"code",    fault.code   },
        {"message", fault.message}
    };

    if (fault.data)
        error["data"] = *fault.data;

    return boost::json::serialize(boost::json::object{
        {"jsonrpc", "2.0"                                                                          },
        {"id",      fault.id ? boost::json::value{std::to_string(*fault.id)} : boost::json::value{}},
        {"error",   std::move(error)                                                               }
    });
}

std::string encode_result(std::uint64_t id, boost::json::value result)
{
    return boost::json::serialize(boost::json::object{
        {"jsonrpc", "2.0"             },
        {"id",      std::to_string(id)},
        {"result",  std::move(result) }
    });
}

} // namespace wiola::remote
