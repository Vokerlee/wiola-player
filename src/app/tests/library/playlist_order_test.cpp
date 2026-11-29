/**
 * @file
 * @brief Owned playlist command outcomes and transactional rollback tests.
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

#include <wiola/app/library/playlist_order.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>

namespace {

using namespace wiola;

std::vector<library::PlaylistEntryRecord> entries()
{
    return {
        {{"a"}, {"shared"}},
        {{"b"}, {"other"} },
        {{"c"}, {"shared"}},
        {{"d"}, {"shared"}}
    };
}

std::vector<library::PlaylistEntryId>
identities(const std::vector<library::PlaylistEntryRecord>& records)
{
    std::vector<library::PlaylistEntryId> result;

    for (const auto& entry : records)
        result.push_back(entry.id);

    return result;
}

TEST(PlaylistOrder, SortedAndFilteredMovesRetainEveryOccurrence)
{
    const auto source = entries();
    app::PlaylistReorder move{
        {{"c"}, {"a"}, {"d"}},
        {{"d"}},
        library::PlaylistEntryId{"c"}
    };
    const auto ordered = app::reordered_playlist_entries(source, move);

    ASSERT_TRUE(ordered);
    EXPECT_EQ(identities(*ordered),
        (std::vector<library::PlaylistEntryId>{{"d"}, {"c"}, {"b"}, {"a"}}));
    EXPECT_EQ((*ordered)[0].media, source[3].media);
    EXPECT_EQ((*ordered)[1].media, source[2].media);
    EXPECT_EQ(source, entries());
}

TEST(PlaylistOrder, InvalidAndStaleRequestsCannotDropOrDuplicateEntries)
{
    const auto source = entries();
    const auto ids = identities(source);
    const std::vector<app::PlaylistReorder> invalid{
        {{},             {{"a"}},        {}                                 },
        {ids,            {},             {}                                 },
        {{{"a"}, {"a"}}, {{"a"}},        {}                                 },
        {{{"missing"}},  {{"missing"}},  {}                                 },
        {ids,            {{"a"}, {"a"}}, {}                                 },
        {ids,            {{"missing"}},  {}                                 },
        {ids,            {{"a"}},        library::PlaylistEntryId{"missing"}},
        {{{"a"}, {"b"}}, {{"a"}},        library::PlaylistEntryId{"c"}      },
        {ids,            {{"a"}},        library::PlaylistEntryId{"a"}      }
    };

    for (const auto& request : invalid)
        EXPECT_FALSE(app::reordered_playlist_entries(source, request));

    auto corrupt = source;
    corrupt.back().id = corrupt.front().id;
    EXPECT_FALSE(app::reordered_playlist_entries(corrupt, {ids, {{"a"}}, {}}));
    EXPECT_EQ(source, entries());
}

TEST(PlaylistOrder, EverySelectionAndProjectionPreserveRecordsAndSelectedRelativeOrder)
{
    const auto source = entries();
    const auto ids = identities(source);

    for (unsigned visible = 1; visible < 16; ++visible) {
        for (unsigned selection = 1; selection < 16; ++selection) {
            if ((selection & visible) != selection)
                continue;

            app::PlaylistReorder request;
            std::vector<library::PlaylistEntryId> hidden, block, remaining;

            for (int index = 3; index >= 0; --index)
                if (visible & (1U << index)) {
                    request.displayed.push_back(ids[index]);
                    (selection & (1U << index) ? block : remaining).push_back(ids[index]);
                }

            for (unsigned index = 0; index < 4; ++index) {
                if (selection & (1U << index))
                    request.moved.push_back(ids[index]);
                if (!(visible & (1U << index)))
                    hidden.push_back(ids[index]);
            }

            for (std::size_t anchor = 0; anchor <= remaining.size(); ++anchor) {
                request.before =
                    anchor < remaining.size() ? std::optional{remaining[anchor]} : std::nullopt;
                const auto ordered = app::reordered_playlist_entries(source, request);

                ASSERT_TRUE(ordered);
                ASSERT_EQ(ordered->size(), source.size());
                auto expected = remaining;
                expected.insert(expected.begin() + static_cast<std::ptrdiff_t>(anchor),
                    block.begin(), block.end());
                std::vector<library::PlaylistEntryId> projected, retained_hidden;

                for (const auto& entry : *ordered)
                    (std::ranges::find(request.displayed, entry.id) != request.displayed.end()
                            ? projected
                            : retained_hidden)
                        .push_back(entry.id);

                EXPECT_EQ(projected, expected);
                EXPECT_EQ(retained_hidden, hidden);

                auto permutation = *ordered;
                std::ranges::sort(permutation, {}, &library::PlaylistEntryRecord::id);
                EXPECT_EQ(permutation, source);
            }
        }
    }
}

} // namespace
