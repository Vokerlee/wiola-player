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

#include "protocol.hpp"

namespace wiola::remote {

/// Stack-local builder. Reserve half the frame allowance for the owning reply's metadata.
class ResponseArray final {
public:
    static constexpr std::size_t maximum_bytes = maximum_response_bytes / 2;

    ResponseArray() = default;
    ResponseArray(const ResponseArray&) = delete;
    ResponseArray& operator=(const ResponseArray&) = delete;

    /// Rejecting a candidate leaves the accepted values and budget unchanged.
    [[nodiscard]] bool append(boost::json::value value);

    [[nodiscard]] std::size_t size() const noexcept { return values_.size(); }

    [[nodiscard]] std::size_t encoded_bytes() const noexcept { return bytes_; }

    [[nodiscard]] boost::json::array release() &&;

private:
    boost::json::array values_;
    std::size_t bytes_{2}; // Empty array brackets.
};

} // namespace wiola::remote
