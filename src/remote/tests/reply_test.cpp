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

#include <gtest/gtest.h>

#include <limits>

namespace wiola::remote {
namespace {

TEST(RemoteReply, RetainsFullWidthCorrelationAndOwnsResults)
{
    std::string message =
        R"({"jsonrpc":"2.0","id":"18446744073709551615","result":{"title":"Русское название"}})";
    auto decoded = decode_reply(message);
    message.clear();

    const auto* result = std::get_if<ReplyResult>(&decoded);
    ASSERT_NE(result, nullptr);
    EXPECT_EQ(result->id, std::numeric_limits<std::uint64_t>::max());
    EXPECT_EQ(result->value.at("title"), "Русское название");
}

TEST(RemoteReply, AcceptsEveryJsonResultAndTheOpeningId)
{
    for (const auto payload : {"null", "false", "0", "[]", "{}", R"("text")"}) {
        const auto text = std::string{R"({"jsonrpc":"2.0","id":"0","result":)"} + payload + "}";
        const auto decoded = decode_reply(text);
        const auto* result = std::get_if<ReplyResult>(&decoded);

        ASSERT_NE(result, nullptr) << payload;
        EXPECT_EQ(result->id, 0);
        EXPECT_EQ(result->value, boost::json::parse(payload));
    }
}

TEST(RemoteReply, DistinguishesServerFaultsAndPreservesStructuredDetails)
{
    const Fault supplied{42, -32010, "stale_target", boost::json::object{{"revision", "99"}}};
    std::string text = encode_fault(supplied);
    const auto decoded = decode_reply(text);
    text.clear();

    const auto* error = std::get_if<Fault>(&decoded);
    ASSERT_NE(error, nullptr);
    EXPECT_EQ(error->id, 42);
    EXPECT_EQ(error->code, -32010);
    EXPECT_EQ(error->message, "stale_target");
    ASSERT_TRUE(error->data);
    EXPECT_EQ(error->data->at("revision"), "99");

    const auto uncorrelated = decode_reply(encode_fault({{}, -32700, "Invalid JSON"}));
    const auto* parse_error = std::get_if<Fault>(&uncorrelated);
    ASSERT_NE(parse_error, nullptr);
    EXPECT_FALSE(parse_error->id);
    EXPECT_FALSE(parse_error->data);
}

TEST(RemoteReply, PreservesPresentNullFaultDataAndOtherJsonValues)
{
    for (const auto payload : {"null", "false", "0", "[]", "{}", R"("detail")"}) {
        const auto expected = boost::json::parse(payload);
        const auto decoded = decode_reply(encode_fault({1, -32010, "reason", expected}));
        const auto* error = std::get_if<Fault>(&decoded);

        ASSERT_NE(error, nullptr);
        ASSERT_TRUE(error->data);
        EXPECT_EQ(*error->data, expected);
    }
}

TEST(RemoteReply, OwnsNotificationsWithoutInventingARequestCorrelation)
{
    std::string text = R"({"jsonrpc":"2.0","method":"player.state","params":{"playing":true}})";
    const auto decoded = decode_reply(text);
    text.clear();

    const auto* notice = std::get_if<Notification>(&decoded);
    ASSERT_NE(notice, nullptr);
    EXPECT_EQ(notice->method, "player.state");
    EXPECT_EQ(notice->parameters.at("playing"), true);

    const auto future = decode_reply(R"({"jsonrpc":"2.0","method":"future.notice"})");
    const auto* unknown = std::get_if<Notification>(&future);
    ASSERT_NE(unknown, nullptr);
    EXPECT_TRUE(unknown->parameters.empty());
}

TEST(RemoteReply, ToleratesAdditiveFieldsWithoutAcceptingAmbiguousEnvelopes)
{
    const auto result = decode_reply(R"({"jsonrpc":"2.0","id":"1","result":true,"future":{}})");
    EXPECT_TRUE(std::holds_alternative<ReplyResult>(result));

    const auto fault = decode_reply(
        R"({"jsonrpc":"2.0","id":"0","error":{"code":1,"message":"reason","future":true},"future":[]})"
    );
    EXPECT_TRUE(std::holds_alternative<Fault>(fault));

    const auto notice =
        decode_reply(R"({"jsonrpc":"2.0","method":"future.notice","params":{},"future":true})");
    EXPECT_TRUE(std::holds_alternative<Notification>(notice));
}

TEST(RemoteReply, RejectsInvalidOrConflictingEnvelopeShapes)
{
    for (const auto text :
        {"[]", "null", "true", R"({})", R"({"id":"1","result":true})",
            R"({"jsonrpc":null,"id":"1","result":true})",
            R"({"jsonrpc":"1.0","id":"1","result":true})", R"({"jsonrpc":"2.0","result":true})",
            R"({"jsonrpc":"2.0","id":"1"})", R"({"jsonrpc":"2.0","id":null,"result":true})",
            R"({"jsonrpc":"2.0","id":1,"result":true})",
            R"({"jsonrpc":"2.0","id":"1","result":null,"error":{"code":1,"message":"bad"}})",
            R"({"jsonrpc":"2.0","id":"1","error":true})", R"({"jsonrpc":"2.0","method":""})",
            R"({"jsonrpc":"2.0","method":1})", R"({"jsonrpc":"2.0","method":"notice","params":[]})",
            R"({"jsonrpc":"2.0","method":"notice","id":null})",
            R"({"jsonrpc":"2.0","method":"notice","result":true})",
            R"({"jsonrpc":"2.0","method":"notice","error":true})"}) {
        const auto decoded = decode_reply(text);

        ASSERT_TRUE(std::holds_alternative<ReplyProblem>(decoded)) << text;
        EXPECT_EQ(std::get<ReplyProblem>(decoded), ReplyProblem::invalid_envelope) << text;
    }
}

TEST(RemoteReply, RejectsNonCanonicalCorrelationWithoutGuessingAnotherRequest)
{
    for (const auto id : {"", "01", "-1", "+1", "1.0", "1 ", "18446744073709551616"}) {
        for (const auto payload : {R"("result":true)", R"("error":{"code":1,"message":"bad"})"}) {
            const auto text =
                std::string{R"({"jsonrpc":"2.0","id":")"} + id + "\"," + payload + "}";
            const auto decoded = decode_reply(text);

            ASSERT_TRUE(std::holds_alternative<ReplyProblem>(decoded)) << text;
            EXPECT_EQ(std::get<ReplyProblem>(decoded), ReplyProblem::invalid_envelope);
        }
    }
}

TEST(RemoteReply, ValidatesErrorCodesAndMessagesBeforePublishingAFault)
{
    for (const auto detail :
        {R"({})", R"({"code":1})", R"({"message":"bad"})", R"({"code":true,"message":"bad"})",
            R"({"code":1.5,"message":"bad"})", R"({"code":2147483648,"message":"bad"})",
            R"({"code":18446744073709551615,"message":"bad"})",
            R"({"code":-2147483649,"message":"bad"})", R"({"code":1,"message":null})"}) {
        const auto text = std::string{R"({"jsonrpc":"2.0","id":"1","error":)"} + detail + "}";
        const auto decoded = decode_reply(text);

        ASSERT_TRUE(std::holds_alternative<ReplyProblem>(decoded)) << detail;
        EXPECT_EQ(std::get<ReplyProblem>(decoded), ReplyProblem::invalid_envelope);
    }

    for (const auto code :
        {std::numeric_limits<std::int32_t>::min(), std::numeric_limits<std::int32_t>::max()}) {
        const auto decoded = decode_reply(encode_fault({1, code, "reason"}));
        const auto* fault = std::get_if<Fault>(&decoded);

        ASSERT_NE(fault, nullptr);
        EXPECT_EQ(fault->code, code);
    }
}

TEST(RemoteReply, BoundsResponseBytesWithoutApplyingTheSmallerRequestLimit)
{
    const std::string prefix = R"({"jsonrpc":"2.0","id":"1","result":")";
    const std::string suffix = "\"}";
    auto text =
        prefix + std::string(maximum_response_bytes - prefix.size() - suffix.size(), 'x') + suffix;
    const auto decoded = decode_reply(text);

    ASSERT_TRUE(std::holds_alternative<ReplyResult>(decoded));
    EXPECT_EQ(std::get<ReplyResult>(decoded).value.as_string().size(),
        maximum_response_bytes - prefix.size() - suffix.size());

    text += ' ';
    EXPECT_EQ(std::get<ReplyProblem>(decode_reply(text)), ReplyProblem::byte_limit);
}

TEST(RemoteReply, RejectsMalformedJsonUtf8DeepValuesAndLongMethods)
{
    const auto deep = std::string{R"({"jsonrpc":"2.0","id":"1","result":)"} + std::string(20, '[') +
        "0" + std::string(20, ']') + "}";
    const auto invalid_utf8 =
        std::string{R"({"jsonrpc":"2.0","id":"1","result":")"} + static_cast<char>(0xff) + "\"}";

    for (const auto& text : {std::string{"{"}, deep, invalid_utf8})
        EXPECT_EQ(std::get<ReplyProblem>(decode_reply(text)), ReplyProblem::invalid_json);

    const auto long_method = boost::json::serialize(boost::json::object{
        {"jsonrpc", "2.0"},
        {"method", std::string(65, 'x')}
    });
    EXPECT_EQ(std::get<ReplyProblem>(decode_reply(long_method)), ReplyProblem::invalid_envelope);
}

} // namespace
} // namespace wiola::remote
