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

#pragma once

#include "control_types.hpp"

#include <deque>

namespace wiola::app {

/// One owner-thread drain, independent bounded reads for every client.
class CompletionHistory final {
public:
    static constexpr std::size_t capacity{64};
    void ingest(engine::OperationReceipt latest, std::optional<engine::OperationId> pending,
        engine::OperationOutcomes outcomes);

    [[nodiscard]] std::uint64_t sequence() const noexcept { return sequence_; }

    [[nodiscard]] ControlCompletions since(std::uint64_t sequence) const;

private:
    void append(engine::OperationReceipt request, ControlCompletionStatus status,
        std::optional<engine::OperationError> error = {});

    std::deque<ControlCompletion> values_;
    std::optional<engine::OperationReceipt> pending_;
    std::uint64_t sequence_{};
    std::uint64_t lost_{};
};

} // namespace wiola::app
