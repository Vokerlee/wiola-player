/**
 * @file
 * @brief Owner-thread repository transactions with complete rollback.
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

#include "commit_receipt.hpp"
#include "revision_delta.hpp"

#include <functional>
#include <memory>

namespace wiola::library {

class LibraryRepository;
class TransactionalRepository;

/// Scoped owner-thread edit. Destruction abandons uncommitted work, including on exceptions.
/// The repository outlives its edits. Persistence sees a frozen candidate; rejection restores
/// records and identity allocators. Observer exceptions never roll back an accepted commit.
class RepositoryTransaction final {
public:
    using Persist = std::function<CommitResult(const LibraryRepository&)>;

    /// Storage-specific edit implementation. Its destructor rolls back unfinished work.
    class Backend {
    public:
        virtual ~Backend() = default;
        Backend(const Backend&) = delete;
        Backend& operator=(const Backend&) = delete;
        Backend(Backend&&) = delete;
        Backend& operator=(Backend&&) = delete;
        [[nodiscard]] virtual CommitResult commit() = 0;

    protected:
        Backend() = default;
    };

    RepositoryTransaction(TransactionalRepository& repository, Persist persist,
        CommitPriority priority = CommitPriority::ordinary);
    ~RepositoryTransaction() = default;
    RepositoryTransaction(const RepositoryTransaction&) = delete;
    RepositoryTransaction& operator=(const RepositoryTransaction&) = delete;
    RepositoryTransaction(RepositoryTransaction&&) = delete;
    RepositoryTransaction& operator=(RepositoryTransaction&&) = delete;

    [[nodiscard]] CommitResult commit() { return backend_->commit(); }

private:
    std::unique_ptr<Backend> backend_;
};

} // namespace wiola::library
