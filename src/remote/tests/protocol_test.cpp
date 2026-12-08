#include "protocol.hpp"

#include <gtest/gtest.h>

#include <limits>

namespace wiola::remote {
namespace {

TEST(RemoteProtocol, PreservesFullWidthIdsAndOwnedParameters)
{
    std::string text =
        R"({"jsonrpc":"2.0","id":"18446744073709551615","method":"player.volume","params":{"position":40}})";
    const auto decoded = decode_request(text);
    text.clear();

    ASSERT_TRUE(std::holds_alternative<Request>(decoded));
    const auto& request = std::get<Request>(decoded);
    EXPECT_EQ(request.id, std::numeric_limits<std::uint64_t>::max());
    EXPECT_EQ(request.method, "player.volume");
    EXPECT_EQ(request.parameters.at("position").as_int64(), 40);
}

TEST(RemoteProtocol, RejectsMalformedIdsWithoutGuessingAnotherRequest)
{
    for (const auto value : {"", "01", "-1", "+1", "1.0", "1 ", "18446744073709551616"}) {
        EXPECT_FALSE(decimal_id(value)) << value;
    }
    EXPECT_EQ(decimal_id("0"), 0);
    EXPECT_EQ(decimal_id("1"), 1);
}

TEST(RemoteProtocol, RejectsBatchNotificationsAndUnknownEnvelopeMembers)
{
    for (const auto text : {"[]", "null", "{", R"({"method":"player.play"})",
             R"({"jsonrpc":"2.0","id":1,"method":"player.play"})",
             R"({"jsonrpc":"1.0","id":"1","method":"player.play"})",
             R"({"jsonrpc":"2.0","id":"1","method":"player.play","params":[]})",
             R"({"jsonrpc":"2.0","id":"1","method":"player.play","extra":true})",
             R"({"jsonrpc":"2.0","id":"0","method":"player.play"})",
             R"({"jsonrpc":"2.0","id":"1","method":"session.open"})"}) {
        EXPECT_TRUE(std::holds_alternative<Fault>(decode_request(text))) << text;
    }
}

TEST(RemoteProtocol, BoundsMessageSizeDepthAndMethodLength)
{
    EXPECT_TRUE(
        std::holds_alternative<Fault>(decode_request(std::string(maximum_request_bytes + 1, ' ')))
    );
    const std::string deep = std::string(20, '[') + "0" + std::string(20, ']');
    EXPECT_EQ(std::get<Fault>(decode_request(deep)).code, -32700);

    const auto text = boost::json::serialize(boost::json::object{
        {"jsonrpc", "2.0"},
        {"id", "1"},
        {"method", std::string(65, 'x')}
    });
    EXPECT_EQ(std::get<Fault>(decode_request(text)).code, -32600);
}

TEST(RemoteProtocol, EncodesCorrelatedResultsAndUncorrelatedParseFailures)
{
    const auto result = boost::json::parse(encode_result(42,
        {
            {"changed", true}
    }));
    EXPECT_EQ(result.at("jsonrpc"), "2.0");
    EXPECT_EQ(result.at("id"), "42");
    EXPECT_EQ(result.at("result").at("changed"), true);

    const auto fault = boost::json::parse(encode_fault({{}, -32700, "Invalid JSON"}));
    EXPECT_TRUE(fault.at("id").is_null());
    EXPECT_EQ(fault.at("error").at("code"), -32700);
    EXPECT_EQ(boost::json::parse(encode_fault({42, -32600, "Invalid request"})).at("id"), "42");
}

TEST(RemoteProtocol, AcceptsSessionOpeningAndAbsentParameters)
{
    EXPECT_TRUE(std::holds_alternative<Request>(decode_request(
        R"({"jsonrpc":"2.0","id":"0","method":"session.open","params":{"version":1}})"
    )));
    const auto request =
        std::get<Request>(decode_request(R"({"jsonrpc":"2.0","id":"1","method":"player.state"})"));
    EXPECT_TRUE(request.parameters.empty());
}

} // namespace
} // namespace wiola::remote
