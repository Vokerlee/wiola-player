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

#include "completion_values.hpp"
#include "dispatch_support.hpp"
#include "reply.hpp"
#include "summary_text.hpp"

#include <wiola/app/control/completion_history.hpp>

#include <limits>

namespace wiola::remote {
namespace {

using test::RemoteDispatch;

TEST_F(RemoteDispatch, CompletionQueriesRemainIndependentAndDoNotPumpPlayback)
{
    EXPECT_TRUE(call("player.completions").at("result").at("values").as_array().empty());
    ASSERT_TRUE(app::test::load(playback));
    player.synchronize();
    const auto initial = call("player.completions").at("result");
    const auto repeated = call("player.completions", R"({"after":"0"})").at("result");
    EXPECT_EQ(initial, repeated);
    ASSERT_FALSE(initial.at("values").as_array().empty());
    EXPECT_EQ(initial.at("values").as_array().back().at("status"), "completed");
    EXPECT_TRUE(initial.at("values").as_array().back().at("error").is_null());

    const auto empty = call(
        "player.completions",
        boost::json::object{
            {"after", initial.at("next")}
    }
    ).at("result");
    EXPECT_TRUE(empty.at("values").as_array().empty());
    EXPECT_FALSE(empty.at("resynchronize").as_bool());
    EXPECT_FALSE(empty.at("more").as_bool());

    const auto future =
        call("player.completions", R"({"after":"18446744073709551615"})").at("result");
    EXPECT_TRUE(future.at("resynchronize").as_bool());
    EXPECT_TRUE(future.at("values").as_array().empty());
}

TEST_F(RemoteDispatch, CompletionCursorValidationIsExplicit)
{
    for (const auto parameters : {R"({"after":0})", R"({"after":"00"})", R"({"after":"-1"})",
             R"({"after":"18446744073709551616"})", R"({"other":true})"})
        EXPECT_EQ(call("player.completions", parameters).at("error").at("code"), -32602);
}

TEST(CompletionWireValues, SeparatesRetirementMediaErrorsAndOutputSetupErrors)
{
    app::ControlCompletions supplied;
    supplied.next = 3;
    supplied.values = {
        {1, {11, engine::OperationKind::open, engine::CommandResult::accepted},
         app::ControlCompletionStatus::retired, {}                                        },
        {2, {12, engine::OperationKind::open, engine::CommandResult::accepted},
         app::ControlCompletionStatus::failed,
         media::Error{media::ErrorCategory::damaged, "bad media"}                         },
        {3, {13, engine::OperationKind::open, engine::CommandResult::accepted},
         app::ControlCompletionStatus::failed,  engine::OutputSetupError{"device refused"}}
    };
    const auto encoded = completion_value(supplied);
    const auto& values = encoded.at("values").as_array();
    ASSERT_EQ(values.size(), 3);
    EXPECT_EQ(values[0].at("operation"), "11");
    EXPECT_EQ(values[0].at("status"), "retired");
    EXPECT_TRUE(values[0].at("error").is_null());
    EXPECT_EQ(values[1].at("error").at("type"), "media");
    EXPECT_EQ(values[1].at("error").at("code"), "damaged");
    EXPECT_EQ(values[2].at("error").at("type"), "output");
    EXPECT_EQ(values[2].at("error").at("code"), "setup_failed");
    EXPECT_EQ(encoded.at("next"), "3");
}

TEST(CompletionWireValues, ByteLimitedHistoryKeepsItsContinuationAndResynchronizationFlag)
{
    app::ControlCompletions supplied;
    supplied.next = app::CompletionHistory::capacity;
    supplied.resynchronize = true;

    for (std::size_t index = 0; index < app::CompletionHistory::capacity; ++index)
        supplied.values.push_back({
            index + 1, {index + 1,                         engine::OperationKind::open, engine::CommandResult::accepted},
            app::ControlCompletionStatus::failed,
            media::Error{media::ErrorCategory::read_failed,
                        std::string(maximum_summary_text_bytes,                         '\n')                          }
        });

    const auto first = completion_value(supplied);
    const auto& values = first.at("values").as_array();
    ASSERT_FALSE(values.empty());
    EXPECT_LT(values.size(), supplied.values.size());
    EXPECT_TRUE(first.at("more").as_bool());
    EXPECT_TRUE(first.at("resynchronize").as_bool());
    EXPECT_EQ(first.at("next"), values.back().at("sequence"));
    EXPECT_LE(encode_result(1, first).size(), maximum_response_bytes);

    supplied.values.erase(supplied.values.begin(), supplied.values.begin() + values.size());
    std::size_t observed = values.size();

    while (!supplied.values.empty()) {
        const auto next = completion_value(supplied);
        const auto count = next.at("values").as_array().size();
        ASSERT_GT(count, 0);
        observed += count;
        supplied.values.erase(supplied.values.begin(), supplied.values.begin() + count);
    }

    EXPECT_EQ(observed, app::CompletionHistory::capacity);
}

TEST(CompletionWireValues, BoundsDiagnosticsAndPreservesWideSequences)
{
    app::ControlCompletions supplied;
    supplied.next = std::numeric_limits<std::uint64_t>::max();
    supplied.values.push_back({
        supplied.next,
        {supplied.next,                   engine::OperationKind::open, engine::CommandResult::accepted},
        app::ControlCompletionStatus::failed,
        media::Error{media::ErrorCategory::timed_out,
               std::string(maximum_summary_text_bytes + 1,                   'x')                           }
    });
    const auto limited = completion_value(supplied);
    const auto& value = limited.at("values").as_array().front();
    EXPECT_EQ(value.at("sequence"), "18446744073709551615");
    EXPECT_EQ(value.at("operation"), "18446744073709551615");
    EXPECT_EQ(value.at("error").at("detail").as_string().size(), maximum_summary_text_bytes);
    EXPECT_TRUE(value.at("error").at("detail_limited").as_bool());

    supplied.values.front().error =
        engine::OutputSetupError{std::string(1, static_cast<char>(0xff))};
    const auto invalid = completion_value(supplied);
    EXPECT_FALSE(invalid.at("values").as_array().front().at("error").at("detail_valid").as_bool());
}

} // namespace
} // namespace wiola::remote
