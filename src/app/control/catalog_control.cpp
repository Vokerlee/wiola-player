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

#include "catalog_control.hpp"

#include <wiola/app/library/saved_playlist_commands.hpp>

#include <algorithm>
#include <atomic>
#include <set>
#include <utility>

namespace wiola::app {
namespace {

std::atomic<std::uint64_t> next_catalog{1};

ControlEffect committed(library::CommitResult commit, std::size_t affected,
    std::size_t unavailable = 0)
{
    const auto durability = !commit ? ControlDurability::failed
        : commit.durable()          ? ControlDurability::saved
                                    : ControlDurability::pending;
    return {static_cast<bool>(commit) && affected != 0, durability, {}, commit ? affected : 0,
        commit ? unavailable : 0, commit.revision, std::move(commit.receipt)};
}

bool bounded(const library::SearchQuery& query)
{
    const auto term = [](const auto& text) {
        return text.size() <= CatalogControl::maximum_term_bytes;
    };
    return term(query.title) && term(query.artist) && term(query.album) && term(query.tags) &&
        query.filters.size() <= CatalogControl::maximum_tag_filters &&
        std::ranges::all_of(query.filters, [&](const auto& filter) {
            return term(filter.key) && term(filter.value) &&
                (filter.mode == library::TagFilterMode::include ||
                    filter.mode == library::TagFilterMode::exclude);
        });
}

} // namespace

CatalogControl::CatalogControl(library::TransactionalRepository& repository,
    const SearchIndex& search, PlaybackQueue::Resolve resolve,
    library::RepositoryTransaction::Persist persist)
    : repository_{repository}
    , search_{search}
    , resolve_{std::move(resolve)}
    , persist_{std::move(persist)}
    , identity_{next_catalog.fetch_add(1, std::memory_order_relaxed)}
{
}

void CatalogControl::check_owner() const noexcept
{
    static_cast<void>(lifetime_.observe().get());
}

ControlQuery<SearchPage> CatalogControl::search(library::SearchQuery query, std::size_t limit,
    std::optional<SearchCursor> cursor) const
{
    check_owner();
    if (!limit || limit > maximum_page_size || !bounded(query))
        return ControlError::invalid_argument;

    query = library::normalized_search_query(std::move(query));
    const CatalogVersion version{identity_, search_.revision()};
    if (cursor && (cursor->version != version || cursor->query != query || !cursor->after.valid()))
        return ControlError::stale_target;

    const auto matches =
        search_.page(query, cursor ? std::optional{cursor->after} : std::nullopt, limit + 1);
    SearchPage result{.version = version};
    const auto count = std::min(limit, matches.size());
    result.tracks.reserve(count);
    for (std::size_t index = 0; index < count; ++index)
        if (const auto* track = repository_.track(matches[index]))
            result.tracks.push_back({track->id, track->display_title(), track->display_artist(),
                track->display_album()});

    if (matches.size() > limit)
        result.next = SearchCursor{version, std::move(query), matches[count - 1]};
    return result;
}

ControlQuery<PlaylistPage> CatalogControl::playlists(std::size_t limit,
    std::optional<PlaylistCursor> cursor) const
{
    check_owner();
    if (!limit || limit > maximum_page_size)
        return ControlError::invalid_argument;

    const CatalogVersion version{identity_, repository_.change_revision()};
    if (cursor && (cursor->version != version || !cursor->after.valid()))
        return ControlError::stale_target;

    auto records = repository_.playlists();
    std::ranges::sort(records, {}, &library::PlaylistRecord::id);
    PlaylistPage result{.version = version};
    for (const auto& record : records) {
        if (cursor && record.id <= cursor->after)
            continue;
        if (result.playlists.size() == limit) {
            result.next = PlaylistCursor{version, result.playlists.back().id};
            break;
        }
        result.playlists.push_back({record.id, record.name, record.entries.size()});
    }
    return result;
}

ControlQuery<PlaylistEntriesPage> CatalogControl::entries(const library::PlaylistId& playlist,
    std::size_t limit, std::optional<PlaylistEntryCursor> cursor) const
{
    check_owner();
    if (!playlist.valid() || !limit || limit > maximum_page_size)
        return ControlError::invalid_argument;

    const CatalogVersion version{identity_, repository_.change_revision()};
    if (cursor && (cursor->version != version || cursor->playlist != playlist))
        return ControlError::stale_target;
    const auto* record = repository_.playlist(playlist);
    if (!record)
        return ControlError::not_found;
    const auto offset = cursor ? cursor->offset : 0;
    if (offset > record->entries.size())
        return ControlError::stale_target;

    PlaylistEntriesPage result{
        .playlist = {record->id, record->name, record->entries.size()},
        .version = version
    };
    const auto end = offset + std::min(limit, record->entries.size() - offset);
    result.entries.reserve(end - offset);
    for (auto index = offset; index < end; ++index) {
        const auto& entry = record->entries[index];
        PlaylistEntrySummary summary{entry.id, entry.media, {}};
        if (const auto* track = repository_.track(entry.media))
            summary.track = CatalogTrack{track->id, track->display_title(), track->display_artist(),
                track->display_album()};
        result.entries.push_back(std::move(summary));
    }
    if (end < record->entries.size())
        result.next = PlaylistEntryCursor{version, playlist, end};
    return result;
}

ControlQuery<PlaybackQueueResult> CatalogControl::open_playlist(PlaybackService& playback,
    const library::PlaylistId& playlist, std::optional<library::PlaylistEntryId> selected) const
{
    check_owner();
    if (!playlist.valid() || (selected && !selected->valid()))
        return ControlError::invalid_argument;
    const auto* record = repository_.playlist(playlist);
    if (!record)
        return ControlError::not_found;
    if (selected && std::ranges::none_of(record->entries, [&](const auto& entry) {
            return entry.id == *selected;
        }))
        return ControlError::not_found;
    if (!resolve_)
        return ControlError::unavailable;
    return PlaybackQueue{}.replace_with_saved_playlist(playback, repository_, playlist, resolve_,
        selected);
}

ControlQuery<ResolvedMedia> CatalogControl::resolve(std::span<const library::MediaId> media) const
{
    check_owner();
    if (media.empty() || std::ranges::any_of(media, [](const auto& id) { return !id.valid(); }))
        return ControlError::invalid_argument;
    if (!resolve_)
        return ControlError::unavailable;

    ResolvedMedia result;
    const auto resolve = resolve_;
    const auto alive = lifetime_.observe();
    for (const auto& id : media) {
        const auto* track = repository_.track(id);
        auto resource = track ? resolve(*track) : std::nullopt;
        if (!alive.get())
            return ControlError::unavailable;
        if (!resource || resource->empty()) {
            ++result.unavailable;
            continue;
        }
        result.resources.push_back(std::move(*resource));
    }
    if (result.resources.empty())
        return ControlError::not_found;
    return result;
}

ControlResult CatalogControl::append_playlist(const library::PlaylistId& playlist,
    const std::vector<MediaTransfer>& media)
{
    check_owner();
    if (!playlist.valid() || media.empty())
        return ControlError::invalid_argument;
    if (!repository_.playlist(playlist))
        return ControlError::not_found;
    if (!persist_)
        return ControlError::unavailable;

    const auto result = PlaylistTransfer{repository_, persist_}.add_to(playlist, media);
    if (!result.commit)
        return ControlError::unavailable;
    return committed(*result.commit, result.added, media.size() - result.added);
}

ControlResult CatalogControl::remove_entries(const library::PlaylistId& playlist,
    std::span<const library::PlaylistEntryId> entries)
{
    check_owner();
    if (!playlist.valid() || entries.empty() ||
        std::ranges::any_of(entries, [](const auto& id) { return !id.valid(); }))
        return ControlError::invalid_argument;
    const auto* record = repository_.playlist(playlist);
    if (!record)
        return ControlError::not_found;
    for (const auto& id : entries)
        if (std::ranges::none_of(record->entries,
                [&](const auto& entry) { return entry.id == id; }))
            return ControlError::not_found;
    if (!persist_)
        return ControlError::unavailable;

    const std::set<library::PlaylistEntryId> unique{entries.begin(), entries.end()};
    const auto commit =
        SavedPlaylistCommands{repository_, persist_}.remove_entries(playlist, entries);
    return committed(commit, unique.size());
}

} // namespace wiola::app
