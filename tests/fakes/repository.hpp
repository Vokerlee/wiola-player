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

#include <wiola/library/in_memory_repository.hpp>
#include <wiola/library/transactional_repository.hpp>

#include <optional>
#include <utility>

namespace wiola::testing {

/// Composition-only catalog implementation: no inheritance or casts to the memory backend.
/// Exercises portable clients and edit dispatch without a second production storage engine.
class ForwardingRepository final : public library::TransactionalRepository {
public:
    enum class Write {
        track,
        playlist,
        append_entry,
        remove_entry,
        create_workspace,
        workspace,
        remove_tag,
        add_tag,
    };
    std::optional<Write> rejected_write;

    bool replace_all(const std::vector<library::TrackRecord>& tracks,
        const std::vector<library::PlaylistRecord>& playlists,
        const std::vector<library::WorkspaceRecord>& workspaces) override
    {
        return records_.replace_all(tracks, playlists, workspaces);
    }

    bool put_track(library::TrackRecord value) override
    {
        if (rejected_write == Write::track)
            return false;

        return records_.put_track(std::move(value));
    }

    const library::TrackRecord* track(const library::MediaId& id) const override
    {
        return records_.track(id);
    }

    std::vector<library::TrackRecord> tracks() const override { return records_.tracks(); }

    library::PlaylistId create_playlist(std::string name) override
    {
        return records_.create_playlist(std::move(name));
    }

    bool put_playlist(library::PlaylistRecord value) override
    {
        if (rejected_write == Write::playlist)
            return false;

        return records_.put_playlist(std::move(value));
    }

    bool rename_playlist(const library::PlaylistId& id, std::string name) override
    {
        return records_.rename_playlist(id, std::move(name));
    }

    bool delete_playlist(const library::PlaylistId& id) override
    {
        return records_.delete_playlist(id);
    }

    const library::PlaylistRecord* playlist(const library::PlaylistId& id) const override
    {
        return records_.playlist(id);
    }

    std::vector<library::PlaylistRecord> playlists() const override { return records_.playlists(); }

    std::optional<library::PlaylistEntryId> append_track(const library::PlaylistId& id,
        const library::MediaId& media) override
    {
        if (rejected_write == Write::append_entry)
            return {};

        return records_.append_track(id, media);
    }

    bool remove_entry(const library::PlaylistId& id, const library::PlaylistEntryId& entry) override
    {
        if (rejected_write == Write::remove_entry)
            return false;

        return records_.remove_entry(id, entry);
    }

    library::WorkspaceId create_workspace(std::filesystem::path root,
        bool recursive = true) override
    {
        if (rejected_write == Write::create_workspace)
            return {};

        return records_.create_workspace(std::move(root), recursive);
    }

    bool put_workspace(library::WorkspaceRecord value) override
    {
        if (rejected_write == Write::workspace)
            return false;

        return records_.put_workspace(std::move(value));
    }

    const library::WorkspaceRecord* workspace(const library::WorkspaceId& id) const override
    {
        return records_.workspace(id);
    }

    std::vector<library::WorkspaceRecord> workspaces() const override
    {
        return records_.workspaces();
    }

    bool delete_workspace(const library::WorkspaceId& id) override
    {
        return records_.delete_workspace(id);
    }

    library::TagId add_tag(const library::MediaId& id, std::string key, std::string value) override
    {
        if (rejected_write == Write::add_tag)
            return {};

        return records_.add_tag(id, std::move(key), std::move(value));
    }

    bool remove_tag(const library::MediaId& id, const library::TagId& tag) override
    {
        if (rejected_write == Write::remove_tag)
            return false;

        return records_.remove_tag(id, tag);
    }

    library::LibraryChanges::Subscription
    observe(library::LibraryChanges::Observer observer) override
    {
        return records_.observe(std::move(observer));
    }

    std::uint64_t change_revision() const noexcept override { return records_.change_revision(); }

    std::shared_ptr<const library::RevisionDelta> staged_delta() const override
    {
        return records_.staged_delta();
    }

    bool omit_edit{false};
    unsigned edits{0};

private:
    class Edit final : public library::RepositoryTransaction::Backend {
    public:
        Edit(library::TransactionalRepository& view, library::InMemoryRepository& records,
            library::RepositoryTransaction::Persist persist, library::CommitPriority priority)
            : transaction_{records,
                  [&view, persist = std::move(persist)](const auto&) { return persist(view); },
                  priority}
        {
        }

        library::CommitResult commit() override { return transaction_.commit(); }

    private:
        library::RepositoryTransaction transaction_;
    };

    std::unique_ptr<library::RepositoryTransaction::Backend> begin_edit(
        library::RepositoryTransaction::Persist persist, library::CommitPriority priority
    ) override
    {
        ++edits;
        return omit_edit ? nullptr
                         : std::make_unique<Edit>(*this, records_, std::move(persist), priority);
    }

    library::InMemoryRepository records_;
};

} // namespace wiola::testing
