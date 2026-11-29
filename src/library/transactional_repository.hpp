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

#include "repository.hpp"
#include "repository_transaction.hpp"

namespace wiola::library {

/// Committed catalog operations, independent of record storage and rollback strategy.
/// All operations belong to one owner thread. Reacquire record pointers after mutation or
/// rollback. Edits are exclusive; commit freezes mutation until persistence accepts/rejects.
class TransactionalRepository : public LibraryRepository {
public:
    /// Atomic validated catalog replacement for restore/import; invalid input changes nothing.
    virtual bool replace_all(const std::vector<TrackRecord>& tracks,
        const std::vector<PlaylistRecord>& playlists,
        const std::vector<WorkspaceRecord>& workspaces) = 0;

    [[nodiscard]] virtual LibraryChanges::Subscription
    observe(LibraryChanges::Observer observer) = 0;
    [[nodiscard]] virtual std::uint64_t change_revision() const noexcept = 0;

    /// Immutable after-values, available to the persistence policy only during commit.
    [[nodiscard]] virtual std::shared_ptr<const RevisionDelta> staged_delta() const = 0;

private:
    friend class RepositoryTransaction;
    [[nodiscard]] virtual std::unique_ptr<RepositoryTransaction::Backend>
    begin_edit(RepositoryTransaction::Persist persist, CommitPriority priority) = 0;
};

} // namespace wiola::library
