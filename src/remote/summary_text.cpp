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

#include "summary_text.hpp"

#include <boost/json.hpp>

#include <algorithm>
#include <utility>

namespace wiola::remote {

SummaryText summary_text(std::string_view text)
{
    auto count = std::min(text.size(), maximum_summary_text_bytes);

    if (count < text.size()) {
        while (count && (static_cast<unsigned char>(text[count]) & 0xc0U) == 0x80U)
            --count;
    }

    std::string value{text.substr(0, count)};
    boost::system::error_code error;
    static_cast<void>(boost::json::parse(boost::json::serialize(boost::json::value{value}), error));

    return {error ? std::string{} : std::move(value), count < text.size(), !error};
}

} // namespace wiola::remote
