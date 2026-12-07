/**
 * @file
 * @brief Application-owned library state, commands, indexes, and background delivery.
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

#ifndef Q_MOC_RUN
#include <app/library/artwork_store.hpp>
#include <app/library/location_index.hpp>
#include <app/library/search_index.hpp>
#include <app/library/tag_key_catalog.hpp>
#include <app/metadata/custom_tag_commands.hpp>
#include <app/workspace/workspace_reconciliation.hpp>
#include <qt/application/metadata/media_revision_publisher.hpp>
#include <qt/application/metadata/metadata_write_service.hpp>
#include <qt/application/workspace/workspace_scan_publisher.hpp>
#include <qt/application/workspace/workspace_watcher.hpp>
#include <qt/queued_delivery.hpp>
#include <qt/storage/library_store.hpp>
#include <qt/storage/snapshot_writer.hpp>
#include <wiola/app/control/catalog_control.hpp>
#include <wiola/app/library/playlist_destination.hpp>
#include <wiola/app/library/saved_playlist_commands.hpp>
#include <wiola/app/metadata/metadata_edit_service.hpp>
#include <wiola/app/metadata/metadata_merge.hpp>
#include <wiola/library/in_memory_repository.hpp>

#include <optional>
#endif
#include <QObject>
#include <QSettings>

namespace wiola::app {

class LibraryPersistence;

/// Desktop-owned lifetime boundary. All record access and commands belong to the QObject thread;
/// worker snapshots return through the queued publishers. Windows borrow this session.
class LibrarySession final : public QObject {
    Q_OBJECT
public:
    explicit LibrarySession(std::shared_ptr<media::MediaProvider> provider,
        QObject* parent = nullptr);
    LibrarySession(std::filesystem::path file, std::shared_ptr<media::MediaProvider> provider,
        QObject* parent = nullptr, persistence::qt::AtomicFileStore::OutputFactory output = {});
    ~LibrarySession() override;
    [[nodiscard]] SnapshotWriteResult shutdown();
    void retry_save();
    [[nodiscard]] SnapshotWriteResult flush();

    [[nodiscard]] library::TransactionalRepository& repository();
    [[nodiscard]] const library::TransactionalRepository& repository() const;
    [[nodiscard]] SavedPlaylistCommands& playlists();
    [[nodiscard]] CustomTagCommands& tags();
    [[nodiscard]] MetadataEditService& metadata_edits();

    [[nodiscard]] MetadataWriteService& file_writes()
    {
        check_owner();
        return writes_;
    }

    [[nodiscard]] PlaylistDestination& playlist_destination();
    /// Owned, owner-thread snapshot safe across repository transactions.
    [[nodiscard]] std::optional<library::TrackRecord> snapshot(const library::MediaId& id) const;
    [[nodiscard]] const SearchIndex& search() const;

    [[nodiscard]] CatalogControl& catalog()
    {
        check_owner();
        return catalog_;
    }

    [[nodiscard]] media::ArtworkReference artwork(const library::MediaId& id) const
    {
        check_owner();
        return artwork_.get(id);
    }

    void request_artwork(const library::MediaId& id);

    [[nodiscard]] const TagKeyCatalog& tag_keys() const
    {
        check_owner();
        return tag_keys_;
    }

    [[nodiscard]] const library::RepositoryTransaction::Persist& persistence() const;
    std::uint64_t scan_workspace(const library::WorkspaceId& id,
        std::vector<std::string> extensions);
    void cancel_workspace_scan(const library::WorkspaceId& id);
    [[nodiscard]] library::MediaId media_at(const std::filesystem::path& location) const;
    [[nodiscard]] WorkspaceWatcher& watcher();

    [[nodiscard]] const QString& restore_error() const noexcept { return restore_error_; }

    void request_metadata(const std::filesystem::path& path);
    void request_metadata(const library::MediaId& media, const std::filesystem::path& path);

signals:
    void library_save_finished(std::uint64_t revision, bool durable);
    void active_destination_changed(const std::optional<wiola::library::PlaylistId>& destination);
    void scan_batch(const wiola::app::WorkspaceScanBatch& batch);
    void metadata_outcome(const wiola::app::MetadataEditOutcome& outcome);
    void status_changed(const QString& status);
    void file_write_outcome(const wiola::app::MetadataWriteResult& result);
    void artwork_changed(const wiola::library::MediaId& media);
    void workspace_changed(const wiola::library::WorkspaceId& id);
    void workspace_scan_started(const wiola::library::WorkspaceId& id, std::uint64_t generation);

private:
    void check_owner() const;
    void publish_metadata(BackgroundMetadataResult result);
    void publish_scan(WorkspaceScanBatch batch);
    void index_changes(const library::LibraryChangeBatch& batch);

    bool accepting_{true};
    std::optional<SnapshotWriteResult> shutdown_result_;
    QSettings settings_;
    persistence::qt::LibraryStore store_;
    persistence::qt::SnapshotWriter snapshot_writer_{store_};
    QueuedDelivery persistence_delivery_{*this};
    library::InMemoryRepository repository_;
    std::unique_ptr<LibraryPersistence> persistence_worker_;
    bool save_failed_{};
    library::RepositoryTransaction::Persist persist_;
    SavedPlaylistCommands playlists_;
    CustomTagCommands tags_;
    MetadataEditService edits_;
    PlaylistDestination destination_;
    SearchIndex search_;
    CatalogControl catalog_{repository_, search_};
    mutable ArtworkStore artwork_;
    std::map<library::MediaId, std::uint64_t> metadata_pending_;
    LocationIndex locations_;
    TagKeyCatalog tag_keys_;
    MetadataMerge merge_;
    WorkspaceReconciliation reconciliation_{persist_};

    struct PendingScan {
        std::uint64_t generation;
        std::vector<WorkspaceScanEntry> entries;
    };

    std::map<library::WorkspaceId, PendingScan> pending_scans_;
    QString restore_error_;
    persistence::qt::LibraryStoreResult restore_result_;
    library::LibraryChanges::Subscription changes_;
    WorkspaceScanPublisher scans_;
    std::unique_ptr<media::FileReplacement> replacement_;
    MetadataWriteService writes_;
    MediaRevisionPublisher metadata_;
    WorkspaceWatcher watcher_;
    std::vector<std::string> workspace_extensions_;
};

[[nodiscard]] std::filesystem::path default_library_file();

} // namespace wiola::app
