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

#include "reply.hpp"

#include <limits>
#include <utility>

namespace wiola::remote {

DecodedReply decode_reply(std::string_view text)
{
    if (text.size() > maximum_response_bytes)
        return ReplyProblem::byte_limit;

    boost::system::error_code error;
    boost::json::parse_options options;
    options.max_depth = 16;
    auto parsed = boost::json::parse(text, error, {}, options);

    if (error)
        return ReplyProblem::invalid_json;

    auto* object = parsed.if_object();

    if (!object)
        return ReplyProblem::invalid_envelope;

    const auto* version = object->if_contains("jsonrpc");

    if (!version || !version->is_string() || version->as_string() != "2.0")
        return ReplyProblem::invalid_envelope;

    const auto* id = object->if_contains("id");
    const auto* method = object->if_contains("method");
    auto* result = object->if_contains("result");
    auto* failure = object->if_contains("error");

    if (method) {
        auto* parameters = object->if_contains("params");

        if (id || result || failure || !method->is_string() || method->as_string().empty() ||
            method->as_string().size() > 64 || (parameters && !parameters->is_object()))
            return ReplyProblem::invalid_envelope;

        return Notification{std::string{method->as_string()},
            parameters ? std::move(parameters->as_object()) : boost::json::object{}};
    }

    if (!id || (result != nullptr) == (failure != nullptr))
        return ReplyProblem::invalid_envelope;

    std::optional<std::uint64_t> correlation;

    if (id->is_string()) {
        correlation = decimal_id(id->as_string());

        if (!correlation)
            return ReplyProblem::invalid_envelope;
    } else if (!id->is_null()) {
        return ReplyProblem::invalid_envelope;
    }

    if (result) {
        if (!correlation)
            return ReplyProblem::invalid_envelope;

        return ReplyResult{*correlation, std::move(*result)};
    }

    auto* detail = failure->if_object();

    if (!detail)
        return ReplyProblem::invalid_envelope;

    const auto* code = detail->if_contains("code");
    const auto* message = detail->if_contains("message");

    if (!code || !code->is_int64() || code->as_int64() < std::numeric_limits<std::int32_t>::min() ||
        code->as_int64() > std::numeric_limits<std::int32_t>::max() || !message ||
        !message->is_string())
        return ReplyProblem::invalid_envelope;

    auto* data = detail->if_contains("data");

    return Fault{correlation, static_cast<int>(code->as_int64()), std::string{message->as_string()},
        data ? std::optional{std::move(*data)} : std::nullopt};
}

} // namespace wiola::remote
