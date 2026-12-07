/**
 * @file
 * @brief Storage contract for tracks, tags, and saved playlists.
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

#include <wiola/library/records.hpp>

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace wiola::library {

class LibraryRepository {
public:
    virtual ~LibraryRepository() = default;

    virtual bool put_track(TrackRecord track) = 0;
    [[nodiscard]] virtual const TrackRecord* track(const MediaId& id) const = 0;
    [[nodiscard]] virtual std::vector<TrackRecord> tracks() const = 0;

    virtual PlaylistId create_playlist(std::string name) = 0;
    virtual bool put_playlist(PlaylistRecord playlist) = 0;
    virtual bool rename_playlist(const PlaylistId& id, std::string name) = 0;
    virtual bool delete_playlist(const PlaylistId& id) = 0;
    [[nodiscard]] virtual const PlaylistRecord* playlist(const PlaylistId& id) const = 0;
    [[nodiscard]] virtual std::vector<PlaylistRecord> playlists() const = 0;
    /// Owned ID-ordered page. Older adapters may use the compatible default; indexed stores
    /// override it to avoid materializing entries that the caller did not request.
    [[nodiscard]] virtual std::vector<PlaylistSummary>
    playlist_summaries(std::optional<PlaylistId> after, std::size_t limit) const;
    virtual std::optional<PlaylistEntryId> append_track(const PlaylistId& playlist,
        const MediaId& media) = 0;
    virtual bool remove_entry(const PlaylistId& playlist, const PlaylistEntryId& entry) = 0;

    /// Stores observed roots with lexical normalization only; native resolution is caller-owned.
    virtual WorkspaceId create_workspace(std::filesystem::path root, bool recursive = true) = 0;
    virtual bool put_workspace(WorkspaceRecord workspace) = 0;
    [[nodiscard]] virtual const WorkspaceRecord* workspace(const WorkspaceId& id) const = 0;
    [[nodiscard]] virtual std::vector<WorkspaceRecord> workspaces() const = 0;
    virtual bool delete_workspace(const WorkspaceId& id) = 0;

    /// Adds one trimmed value. Normalized duplicates, invalid text, and overflow are rejected.
    virtual TagId add_tag(const MediaId& media, std::string key, std::string value) = 0;
    virtual bool remove_tag(const MediaId& media, const TagId& tag) = 0;
};

} // namespace wiola::library
