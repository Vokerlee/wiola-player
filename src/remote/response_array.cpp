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

#include <utility>

namespace wiola::remote {

bool ResponseArray::append(boost::json::value value)
{
    const auto bytes = boost::json::serialize(value).size();
    const auto separator = values_.empty() ? 0U : 1U;
    const auto available = maximum_bytes - bytes_;

    if (separator > available || bytes > available - separator)
        return false;

    values_.push_back(std::move(value));
    bytes_ += separator + bytes;
    return true;
}

boost::json::array ResponseArray::release() &&
{
    bytes_ = 2;
    return std::exchange(values_, {});
}

} // namespace wiola::remote
