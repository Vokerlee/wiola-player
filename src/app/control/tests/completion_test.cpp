/**
 * @file
 * @brief Application-owned control facade and owned listener state.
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

#include "support.hpp"

namespace wiola::app::test {
namespace {

engine::OperationReceipt receipt(engine::OperationId id)
{
    return {id, engine::OperationKind::open, engine::CommandResult::accepted};
}

} // namespace

TEST(ControlCompletions, RetiredRequestsAreDistinctFromCompletedAndFailedRequests)
{
    CompletionHistory history;
    history.ingest(receipt(1), 1, {});
    history.ingest(receipt(2), 2, {});
    history.ingest(receipt(2), {},
        {{{2, engine::OperationKind::open,
             media::Error{media::ErrorCategory::damaged, "bad media"}}},
            false});

    const auto first = history.since(0);
    ASSERT_EQ(first.values.size(), 2);
    EXPECT_EQ(first.values[0].request.id, 1);
    EXPECT_EQ(first.values[0].status, ControlCompletionStatus::retired);
    EXPECT_EQ(first.values[1].request.id, 2);
    EXPECT_EQ(first.values[1].status, ControlCompletionStatus::failed);
    ASSERT_TRUE(first.values[1].error);
    EXPECT_FALSE(first.resynchronize);
    EXPECT_EQ(history.since(0).values.size(), 2);
    EXPECT_TRUE(history.since(first.next).values.empty());

    history.ingest(receipt(3), {}, {{{3, engine::OperationKind::open, {}}}, false});
    EXPECT_EQ(history.since(first.next).values.front().status, ControlCompletionStatus::completed);
}

TEST(ControlCompletions, UpstreamAndClientOverflowRequireResynchronization)
{
    CompletionHistory history;
    history.ingest(receipt(1), {}, {{}, true});
    EXPECT_TRUE(history.since(0).resynchronize);
    const auto first = history.since(0).next;
    EXPECT_FALSE(history.since(first).resynchronize);

    for (std::size_t i = 1; i <= CompletionHistory::capacity + 1; ++i)
        history.ingest(receipt(i), {}, {{{i, engine::OperationKind::open, {}}}, false});

    const auto page = history.since(first);
    EXPECT_TRUE(page.resynchronize);
    EXPECT_EQ(page.values.size(), CompletionHistory::capacity);
    EXPECT_TRUE(history.since(page.next + 1).resynchronize);
}

TEST(ControlCompletions, LogicalCancellationIsRetiredWhileLostCompletionRemainsUnknown)
{
    CompletionHistory history;
    history.ingest(receipt(1), 1, {});
    history.ingest(receipt(1), {}, {});
    ASSERT_EQ(history.since(0).values.size(), 1);
    EXPECT_EQ(history.since(0).values.front().status, ControlCompletionStatus::retired);

    const auto cursor = history.since(0).next;
    history.ingest(receipt(2), 2, {});
    history.ingest(receipt(2), {}, {{}, true});
    EXPECT_TRUE(history.since(cursor).resynchronize);
    EXPECT_TRUE(history.since(cursor).values.empty());

    history.ingest({}, {}, {{{1, engine::OperationKind::metadata, {}}}, false});
    EXPECT_TRUE(history.since(cursor).values.empty());
}

TEST_F(PlayerControlTest, NavigationReceiptCorrelatesWithOneSharedCompletion)
{
    PlayerControl control{playback, volume};
    ASSERT_TRUE(load(playback));
    playback.add({
        media::ResourceReference{"test", "next", "Next"}
    });
    control.synchronize();
    const auto cursor = control.completions().next;

    const auto effect = std::get<ControlEffect>(control.skip(TrackDirection::next));
    ASSERT_TRUE(effect.operation);
    EXPECT_NE(effect.operation->id, 0);
    ASSERT_TRUE(complete_load(playback));
    control.synchronize();

    const auto result = control.completions(cursor);
    ASSERT_EQ(result.values.size(), 1);
    EXPECT_EQ(result.values.front().request, *effect.operation);
    EXPECT_EQ(result.values.front().status, ControlCompletionStatus::completed);
    EXPECT_EQ(control.completions(cursor).values.size(), 1);
}

} // namespace wiola::app::test
