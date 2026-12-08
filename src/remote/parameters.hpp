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

#include <cmath>
#include <initializer_list>
#include <limits>
#include <stdexcept>

namespace wiola::remote {

class InvalidParameters final : public std::invalid_argument {
public:
    InvalidParameters()
        : std::invalid_argument{"Invalid method parameters"}
    {
    }
};

class Parameters final {
public:
    Parameters(const boost::json::object& values, std::initializer_list<std::string_view> allowed)
        : values_{values}
    {
        for (const auto& member : values) {
            bool known{};
            for (const auto key : allowed)
                known = known || member.key() == key;
            if (!known)
                throw InvalidParameters{};
        }
    }

    [[nodiscard]] std::string text(std::string_view key) const
    {
        const auto* value = values_.if_contains(key);
        if (!value || !value->is_string() || value->as_string().empty() ||
            value->as_string().size() > 1024)
            throw InvalidParameters{};
        return std::string{value->as_string()};
    }

    [[nodiscard]] std::uint64_t id(std::string_view key) const
    {
        const auto value = decimal_id(text(key));
        if (!value || !*value)
            throw InvalidParameters{};
        return *value;
    }

    [[nodiscard]] bool flag(std::string_view key) const
    {
        const auto* value = values_.if_contains(key);
        if (!value || !value->is_bool())
            throw InvalidParameters{};
        return value->as_bool();
    }

    [[nodiscard]] int integer(std::string_view key) const
    {
        const auto* value = values_.if_contains(key);
        if (!value || !value->is_int64() || value->as_int64() < std::numeric_limits<int>::min() ||
            value->as_int64() > std::numeric_limits<int>::max())
            throw InvalidParameters{};
        return static_cast<int>(value->as_int64());
    }

    [[nodiscard]] double number(std::string_view key) const
    {
        const auto* value = values_.if_contains(key);
        if (!value || !value->is_number())
            throw InvalidParameters{};
        const auto number = value->to_number<double>();
        if (!std::isfinite(number))
            throw InvalidParameters{};
        return number;
    }

private:
    const boost::json::object& values_;
};

} // namespace wiola::remote
