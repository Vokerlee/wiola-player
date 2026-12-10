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

#pragma once

#include <wiola/app/control/queue_control.hpp>

#include <boost/json.hpp>

#include <cstddef>
#include <optional>

namespace wiola::remote {

struct QueueQuery {
    std::size_t limit{app::QueueControl::maximum_page_size};
    std::optional<app::QueueCursor> cursor;
};

[[nodiscard]] QueueQuery read_queue_query(const boost::json::object& parameters);
[[nodiscard]] boost::json::value queue_value(const app::QueuePage& page);

} // namespace wiola::remote
