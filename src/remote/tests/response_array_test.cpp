/**
 * @file
 * @brief Bounded JSON-RPC envelopes for the local control adapter.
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

#include "response_array.hpp"

#include <allocation_failure.hpp>

#include <gtest/gtest.h>

namespace wiola::remote {
namespace {

TEST(ResponseArray, CountsActualJsonBytesAndLeavesRejectedCandidatesOut)
{
    ResponseArray array;
    EXPECT_EQ(array.encoded_bytes(), 2);
    EXPECT_TRUE(array.append("quoted \" value"));
    EXPECT_TRUE(array.append(nullptr));
    const auto count = array.encoded_bytes();
    EXPECT_FALSE(array.append(boost::json::value{std::string(ResponseArray::maximum_bytes, 'x')}));
    EXPECT_EQ(array.encoded_bytes(), count);
    EXPECT_EQ(array.size(), 2);

    const auto values = std::move(array).release();
    EXPECT_EQ(boost::json::serialize(values).size(), count);
    EXPECT_EQ(values.size(), 2);
    EXPECT_EQ(array.size(), 0);
    EXPECT_EQ(array.encoded_bytes(), 2);
    EXPECT_TRUE(array.append(true));
}

TEST(ResponseArray, AcceptsTheExactBudgetWithoutUnderflowingOnTheNextValue)
{
    ResponseArray array;
    ASSERT_TRUE(array.append(boost::json::value{
        std::string(ResponseArray::maximum_bytes - 4, 'x')}));
    EXPECT_EQ(array.encoded_bytes(), ResponseArray::maximum_bytes);
    EXPECT_FALSE(array.append(nullptr));
    EXPECT_EQ(array.size(), 1);
    EXPECT_EQ(boost::json::serialize(std::move(array).release()).size(),
        ResponseArray::maximum_bytes);
}

#if WIOLA_TEST_ALLOCATOR_REPLACEMENT
TEST(ResponseArray, AllocationFailurePreservesAcceptedValuesAndTheirBudget)
{
    ResponseArray array;
    ASSERT_TRUE(array.append(true));
    const auto original = array.encoded_bytes();
    boost::json::value value{std::string(4096, 'x')};
    bool failed{};

    {
        wiola::testing::AllocationFailure failure{0};

        try {
            static_cast<void>(array.append(std::move(value)));
        } catch (const std::bad_alloc&) {
            failed = true;
        }
    }

    EXPECT_TRUE(failed);
    EXPECT_EQ(array.size(), 1);
    EXPECT_EQ(array.encoded_bytes(), original);
    EXPECT_TRUE(array.append(false));
}
#endif

} // namespace
} // namespace wiola::remote
