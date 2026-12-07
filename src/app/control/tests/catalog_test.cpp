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

#include "support.hpp"

#include <wiola/library/in_memory_repository.hpp>

namespace wiola::app::test {
namespace {

class CatalogControlTest : public PlayerControlTest {
protected:
    void add(std::string id, std::string title)
    {
        library::TrackRecord track;
        track.id = {std::move(id)};
        track.embedded.title = std::move(title);
        track.embedded.artist = "Artist";
        ASSERT_TRUE(repository.put_track(track));
        ASSERT_TRUE(index.upsert(track));
    }

    library::InMemoryRepository repository;
    SearchIndex index;
    CatalogControl catalog{repository, index};
};

} // namespace

TEST_F(CatalogControlTest, SearchPagesAreOwnedBoundedAndDeterministicAcrossDuplicateNames)
{
    add("one", "Песня");
    add("two", "Песня");
    PlayerControl control{playback, volume};
    control.bind_catalog(catalog.handle());
    const library::SearchQuery query{.title = "Песня", .artist = "artist"};
    const auto first = std::get<SearchPage>(control.search(query, 1));
    ASSERT_EQ(first.tracks.size(), 1);
    ASSERT_TRUE(first.next);
    EXPECT_EQ(first.tracks.front().id, library::MediaId{"one"});
    const auto second = std::get<SearchPage>(control.search(query, 1, first.next));
    ASSERT_EQ(second.tracks.size(), 1);
    EXPECT_EQ(second.tracks.front().id, library::MediaId{"two"});
    EXPECT_FALSE(second.next);

    add("three", "Other");
    EXPECT_EQ(std::get<ControlError>(control.search(query, 1, first.next)),
        ControlError::stale_target);
    EXPECT_EQ(first.tracks.front().title, "Песня");
    EXPECT_TRUE(std::get<SearchPage>(control.search({.title = "absent"})).tracks.empty());
}

TEST_F(CatalogControlTest, SearchRejectsInvalidLimitsQueriesAndForeignCursors)
{
    add("one", "Song");
    add("two", "Song");
    EXPECT_EQ(std::get<ControlError>(catalog.search({}, 0)), ControlError::invalid_argument);
    EXPECT_EQ(std::get<ControlError>(catalog.search({}, CatalogControl::maximum_page_size + 1)),
        ControlError::invalid_argument);
    EXPECT_EQ(std::get<ControlError>(catalog.search(
                  {.title = std::string(CatalogControl::maximum_term_bytes + 1, 'a')}
              )),
        ControlError::invalid_argument);
    const auto first = std::get<SearchPage>(catalog.search({}, 1));
    ASSERT_TRUE(first.next);
    EXPECT_EQ(std::get<ControlError>(catalog.search({.artist = "other"}, 1, first.next)),
        ControlError::stale_target);
    CatalogControl replacement{repository, index};
    EXPECT_EQ(std::get<ControlError>(replacement.search({}, 1, first.next)),
        ControlError::stale_target);
}

TEST_F(CatalogControlTest, TagFilterValidationAndMatchingUseTheExistingStructuredSearch)
{
    add("one", "Song");
    const library::SearchQuery include{.filters = {{"mood", "happy"}}};
    EXPECT_TRUE(std::get<SearchPage>(catalog.search(include)).tracks.empty());

    library::SearchQuery exclude{.filters = {{"mood", "happy", library::TagFilterMode::exclude}}};
    EXPECT_EQ(std::get<SearchPage>(catalog.search(exclude)).tracks.size(), 1);
    exclude.filters.front().mode = static_cast<library::TagFilterMode>(99);
    EXPECT_EQ(std::get<ControlError>(catalog.search(exclude)), ControlError::invalid_argument);

    library::SearchQuery oversized;
    oversized.filters.resize(CatalogControl::maximum_tag_filters + 1);
    EXPECT_EQ(std::get<ControlError>(catalog.search(oversized)), ControlError::invalid_argument);
    oversized.filters.resize(1);
    oversized.filters.front().value.assign(CatalogControl::maximum_term_bytes + 1, 'a');
    EXPECT_EQ(std::get<ControlError>(catalog.search(oversized)), ControlError::invalid_argument);
}

TEST_F(PlayerControlTest, CatalogHandlesExpireAndShutdownRejectsSearch)
{
    PlayerControl control{playback, volume};
    EXPECT_EQ(std::get<ControlError>(control.search({})), ControlError::unavailable);
    {
        library::InMemoryRepository repository;
        SearchIndex index;
        CatalogControl catalog{repository, index};
        control.bind_catalog(catalog.handle());
        EXPECT_TRUE(std::get<SearchPage>(control.search({})).tracks.empty());
    }
    EXPECT_EQ(std::get<ControlError>(control.search({})), ControlError::unavailable);
    playback.stop_accepting();
    EXPECT_EQ(std::get<ControlError>(control.search({})), ControlError::shutting_down);
}

} // namespace wiola::app::test
