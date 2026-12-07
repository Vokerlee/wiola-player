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

#include "completion_history.hpp"

#include <algorithm>
#include <utility>

namespace wiola::app {

void CompletionHistory::append(engine::OperationReceipt request, ControlCompletionStatus status,
    std::optional<engine::OperationError> error)
{
    values_.push_back({sequence_ + 1, request, status, std::move(error)});
    ++sequence_;
    if (values_.size() > capacity) {
        lost_ = std::max(lost_, values_.front().sequence);
        values_.pop_front();
    }
}

void CompletionHistory::ingest(engine::OperationReceipt latest,
    std::optional<engine::OperationId> pending, engine::OperationOutcomes outcomes)
{
    if (outcomes.overflowed) {
        lost_ = ++sequence_;
        pending_.reset();
    }

    bool latest_completed = false;
    for (auto& outcome : outcomes.values) {
        if (outcome.operation != engine::OperationKind::open)
            continue;

        latest_completed = latest_completed || outcome.id == latest.id;
        if (pending_ && pending_->id == outcome.id)
            pending_.reset();

        const auto status =
            outcome.error ? ControlCompletionStatus::failed : ControlCompletionStatus::completed;
        append({outcome.id, outcome.operation, engine::CommandResult::accepted}, status,
            std::move(outcome.error));
    }

    if (pending_ && (!pending || *pending != pending_->id)) {
        append(*pending_, ControlCompletionStatus::retired);
        pending_.reset();
    }

    if (latest.id && pending == latest.id && !latest_completed)
        pending_ = latest;
}

ControlCompletions CompletionHistory::since(std::uint64_t sequence) const
{
    ControlCompletions result{.next = sequence_,
        .resynchronize = sequence < lost_ || sequence > sequence_};
    for (const auto& value : values_)
        if (value.sequence > sequence)
            result.values.push_back(value);
    return result;
}

} // namespace wiola::app
