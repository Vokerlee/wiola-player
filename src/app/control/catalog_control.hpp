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

#include <wiola/app/library/playlist_transfer.hpp>
#include <wiola/app/library/search_index.hpp>
#include <wiola/app/playback/playback_queue.hpp>
#include <wiola/foundation/owner_thread_lifetime.hpp>
#include <wiola/library/transactional_repository.hpp>

#include <span>

namespace wiola::app {

struct CatalogVersion {
    std::uint64_t catalog{};
    std::uint64_t revision{};
    bool operator==(const CatalogVersion&) const = default;
};

struct SearchCursor {
    CatalogVersion version;
    library::SearchQuery query;
    library::MediaId after;
};

struct CatalogTrack {
    library::MediaId id;
    std::string title, artist, album;
};

struct SearchPage {
    std::vector<CatalogTrack> tracks;
    CatalogVersion version;
    std::optional<SearchCursor> next;
};

struct PlaylistSummary {
    library::PlaylistId id;
    std::string name;
    std::size_t entries{};
};

struct PlaylistCursor {
    CatalogVersion version;
    library::PlaylistId after;
};

struct PlaylistPage {
    std::vector<PlaylistSummary> playlists;
    CatalogVersion version;
    std::optional<PlaylistCursor> next;
};

struct PlaylistEntrySummary {
    library::PlaylistEntryId id;
    library::MediaId media;
    std::optional<CatalogTrack> track;
};

struct PlaylistEntryCursor {
    CatalogVersion version;
    library::PlaylistId playlist;
    std::size_t offset{};
};

struct PlaylistEntriesPage {
    PlaylistSummary playlist;
    std::vector<PlaylistEntrySummary> entries;
    CatalogVersion version;
    std::optional<PlaylistEntryCursor> next;
};

struct ResolvedMedia {
    std::vector<media::ResourceReference> resources;
    std::size_t unavailable{};
};

/// One owner-thread catalog view. The nonmoving host owns repository and index before it.
class CatalogControl final {
public:
    static constexpr std::size_t maximum_page_size{128};
    static constexpr std::size_t maximum_term_bytes{1024};
    static constexpr std::size_t maximum_tag_filters{16};
    using Handle = core::OwnerThreadLifetime<CatalogControl>::Observation;

    CatalogControl(library::TransactionalRepository& repository, const SearchIndex& search,
        PlaybackQueue::Resolve resolve = {}, library::RepositoryTransaction::Persist persist = {});
    CatalogControl(const CatalogControl&) = delete;
    CatalogControl& operator=(const CatalogControl&) = delete;

    [[nodiscard]] Handle handle() const noexcept { return lifetime_.observe(); }

    [[nodiscard]] ControlQuery<SearchPage> search(library::SearchQuery query,
        std::size_t limit = maximum_page_size, std::optional<SearchCursor> cursor = {}) const;

    [[nodiscard]] ControlQuery<PlaylistPage> playlists(std::size_t limit = maximum_page_size,
        std::optional<PlaylistCursor> cursor = {}) const;
    [[nodiscard]] ControlQuery<PlaylistEntriesPage> entries(const library::PlaylistId& playlist,
        std::size_t limit = maximum_page_size,
        std::optional<PlaylistEntryCursor> cursor = {}) const;

    [[nodiscard]] ControlQuery<ResolvedMedia>
    resolve(std::span<const library::MediaId> media) const;

    [[nodiscard]] ControlQuery<PlaybackQueueResult> open_playlist(PlaybackService& playback,
        const library::PlaylistId& playlist,
        std::optional<library::PlaylistEntryId> selected = {}) const;

    [[nodiscard]] ControlResult append_playlist(const library::PlaylistId& playlist,
        const std::vector<MediaTransfer>& media);
    [[nodiscard]] ControlResult remove_entries(const library::PlaylistId& playlist,
        std::span<const library::PlaylistEntryId> entries);

private:
    void check_owner() const noexcept;

    library::TransactionalRepository& repository_;
    const SearchIndex& search_;
    PlaybackQueue::Resolve resolve_;
    library::RepositoryTransaction::Persist persist_;
    const std::uint64_t identity_;
    core::OwnerThreadLifetime<CatalogControl> lifetime_{*this};
};

} // namespace wiola::app
