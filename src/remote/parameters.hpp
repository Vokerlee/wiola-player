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

#include <initializer_list>
#include <stdexcept>

namespace wiola::remote {

class InvalidParameters final : public std::invalid_argument {
public:
    InvalidParameters();
    ~InvalidParameters() override;
};

class Parameters final {
public:
    Parameters(const boost::json::object& values, std::initializer_list<std::string_view> allowed);

    [[nodiscard]] std::string text(std::string_view key) const;
    [[nodiscard]] std::uint64_t id(std::string_view key) const;
    [[nodiscard]] std::uint64_t sequence(std::string_view key) const;
    [[nodiscard]] bool flag(std::string_view key) const;
    [[nodiscard]] int integer(std::string_view key) const;
    [[nodiscard]] double number(std::string_view key) const;

private:
    const boost::json::object& values_;
};

} // namespace wiola::remote
