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

#include "dispatch_support.hpp"
#include "queue_values.hpp"
#include "reply.hpp"
#include "summary_text.hpp"

#include <limits>
#include <set>

namespace wiola::remote {
namespace {

using test::RemoteDispatch;

TEST_F(RemoteDispatch, QueueQueriesPreserveDuplicateOccurrencesAndPlaybackIdentity)
{
    playback.add({
        {"test", "one", "One"},
        {"test", "one", "One"}
    });
    ASSERT_TRUE(app::test::complete_load(playback));
    const auto first = call("queue.list", R"({"limit":1})").at("result");
    const auto& tracks = first.at("tracks").as_array();
    ASSERT_EQ(tracks.size(), 1);
    EXPECT_EQ(first.at("total"), 2);
    EXPECT_EQ(first.at("selected"), tracks.front().at("id"));
    EXPECT_EQ(first.at("installed").at("occurrence"), tracks.front().at("id"));
    ASSERT_TRUE(first.at("next").is_object());

    const auto second = call(
        "queue.list",
        boost::json::object{
            {"limit",  1               },
            {"cursor", first.at("next")}
    }
    ).at("result");
    ASSERT_EQ(second.at("tracks").as_array().size(), 1);
    EXPECT_NE(second.at("tracks").as_array().front().at("id"), tracks.front().at("id"));
    EXPECT_TRUE(second.at("next").is_null());
    EXPECT_FALSE(second.at("playing").as_bool());

    static_cast<void>(player.set_playback(app::PlaybackIntent::playing));
    EXPECT_TRUE(call("queue.list").at("result").at("playing").as_bool());
    playback.clear();

    EXPECT_EQ(call("queue.list",
                  boost::json::object{
                      {"cursor", first.at("next")}
    })
                  .at("error")
                  .at("message"),
        "stale_target");
    EXPECT_EQ(first.at("total"), 2);
}

TEST_F(RemoteDispatch, EmptyAndClosedQueuesRemainExplicit)
{
    const auto empty = call("queue.list", R"({"cursor":null})").at("result");
    EXPECT_TRUE(empty.at("tracks").as_array().empty());
    EXPECT_EQ(empty.at("total"), 0);
    EXPECT_TRUE(empty.at("selected").is_null());
    EXPECT_TRUE(empty.at("installed").is_null());
    EXPECT_TRUE(empty.at("next").is_null());

    playback.stop_accepting();
    EXPECT_EQ(call("queue.list").at("error").at("message"), "shutting_down");
}

TEST_F(RemoteDispatch, MalformedQueueQueriesRejectBeforeReadingNativeState)
{
    for (const auto parameters :
        {R"({"limit":0})", R"({"limit":-1})", R"({"limit":129})", R"({"limit":true})",
            R"({"limit":1.5})", R"({"unknown":1})", R"({"cursor":[]})", R"({"cursor":{}})",
            R"({"cursor":{"queue":"1","structure":"0","metadata":"0","after":"0"}})",
            R"({"cursor":{"queue":"0","structure":"0","metadata":"0","after":"1"}})",
            R"({"cursor":{"queue":"1","structure":"00","metadata":"0","after":"1"}})",
            R"({"cursor":{"queue":"1","structure":0,"metadata":"0","after":"1"}})",
            R"({"cursor":{"queue":"1","structure":"0","metadata":"0","after":"1","extra":true}})"}) {
        EXPECT_EQ(call("queue.list", parameters).at("error").at("code"), -32602) << parameters;
    }
}

TEST(QueueWireValues, ByteLimitedPagesContinueAfterTheLastEmittedOccurrence)
{
    app::QueuePage supplied{
        .version = {1, 2, 3},
        .total = app::QueueControl::maximum_page_size
    };
    const auto long_text = std::string(maximum_summary_text_bytes, '\n');

    for (std::size_t index = 0; index < supplied.total; ++index)
        supplied.tracks.push_back({
            {index + 1},
            {"test", "opaque", long_text},
            long_text, long_text, long_text
        });

    std::set<std::string> seen;

    while (!supplied.tracks.empty()) {
        const auto page = queue_value(supplied);
        const auto& tracks = page.at("tracks").as_array();
        ASSERT_FALSE(tracks.empty());
        EXPECT_LE(encode_result(1, page).size(), maximum_response_bytes);
        EXPECT_TRUE(std::holds_alternative<ReplyResult>(decode_reply(encode_result(1, page))));

        for (const auto& track : tracks)
            EXPECT_TRUE(seen.insert(std::string{track.at("id").as_string()}).second);

        const auto count = tracks.size();

        if (count < supplied.tracks.size()) {
            ASSERT_TRUE(page.at("next").is_object());
            EXPECT_EQ(page.at("next").at("after"), tracks.back().at("id"));
            const auto query = read_queue_query({
                {"cursor", page.at("next")}
            });
            ASSERT_TRUE(query.cursor);
            EXPECT_EQ(query.cursor->after, supplied.tracks[count - 1].id);
        } else {
            EXPECT_TRUE(page.at("next").is_null());
        }

        supplied.tracks.erase(supplied.tracks.begin(), supplied.tracks.begin() + count);
    }

    EXPECT_EQ(seen.size(), app::QueueControl::maximum_page_size);
}

TEST(QueueWireValues, MarksLimitedAndInvalidSummariesWithoutChangingIdentity)
{
    app::QueuePage supplied;
    supplied.tracks.push_back({
        {42},
        {"provider", "opaque-key", "label"},
        std::string(maximum_summary_text_bytes + 1, 'x'),
        std::string(1, static_cast<char>(0xff)), "album"
    });
    const auto page = queue_value(supplied);
    const auto& track = page.at("tracks").as_array().front();

    EXPECT_EQ(track.at("id"), "42");
    EXPECT_EQ(track.at("title").as_string().size(), maximum_summary_text_bytes);
    EXPECT_TRUE(track.at("artist").as_string().empty());
    EXPECT_TRUE(track.at("text_limited").as_bool());
    EXPECT_FALSE(track.at("text_valid").as_bool());
    EXPECT_FALSE(track.as_object().contains("resource"));
    EXPECT_EQ(supplied.tracks.front().artist.size(), 1);
}

TEST(QueueWireValues, KeepsWideVersionsAndOccurrenceIdsAsCanonicalStrings)
{
    app::QueuePage supplied{
        .version = {std::numeric_limits<std::uint64_t>::max(),
                    std::numeric_limits<std::size_t>::max(), std::numeric_limits<std::size_t>::max()}
    };
    supplied.next = app::QueueCursor{supplied.version, {std::numeric_limits<std::uint64_t>::max()}};
    const auto value = queue_value(supplied);
    const auto decoded = read_queue_query({
        {"cursor", value.at("next")}
    });

    ASSERT_TRUE(decoded.cursor);
    EXPECT_EQ(decoded.cursor->version, supplied.version);
    EXPECT_EQ(decoded.cursor->after, supplied.next->after);
    EXPECT_EQ(value.at("version").at("queue"), "18446744073709551615");
}

TEST(SummaryText, KeepsUnicodeBoundariesAndReportsInvalidPrefixes)
{
    const std::string exact = std::string(maximum_summary_text_bytes - 2, 'x') + "я";
    const auto unchanged = summary_text(exact);
    EXPECT_EQ(unchanged.value, exact);
    EXPECT_FALSE(unchanged.limited);
    EXPECT_TRUE(unchanged.valid);

    const auto cut = summary_text(std::string(maximum_summary_text_bytes - 1, 'x') + "я");
    EXPECT_EQ(cut.value, std::string(maximum_summary_text_bytes - 1, 'x'));
    EXPECT_TRUE(cut.limited);
    EXPECT_TRUE(cut.valid);

    const auto invalid = summary_text(std::string(1, static_cast<char>(0xff)));
    EXPECT_TRUE(invalid.value.empty());
    EXPECT_FALSE(invalid.valid);

    const auto empty = summary_text("");
    EXPECT_TRUE(empty.value.empty());
    EXPECT_TRUE(empty.valid);

    const auto continuations =
        summary_text(std::string(maximum_summary_text_bytes + 1, static_cast<char>(0x80)));
    EXPECT_TRUE(continuations.value.empty());
    EXPECT_TRUE(continuations.limited);
}

} // namespace
} // namespace wiola::remote
