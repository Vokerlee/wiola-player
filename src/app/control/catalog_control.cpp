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

#include <algorithm>
#include <atomic>
#include <utility>

namespace wiola::app {
namespace {

std::atomic<std::uint64_t> next_catalog{1};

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
    const SearchIndex& search)
    : repository_{repository}
    , search_{search}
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

} // namespace wiola::app
