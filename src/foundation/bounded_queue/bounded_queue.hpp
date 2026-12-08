/**
 * @file
 * @brief Fixed-capacity owned FIFO with allocation-free handoff.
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

#include <array>
#include <cstddef>
#include <optional>
#include <type_traits>
#include <utility>

namespace wiola::core {

/// One owner or externally synchronized access. Full admission leaves the supplied value intact.
template<typename T, std::size_t Capacity>
    requires(Capacity > 0 && std::is_nothrow_move_constructible_v<T> &&
        std::is_nothrow_destructible_v<T>)
class BoundedQueue final {
public:
    BoundedQueue() noexcept = default;
    BoundedQueue(const BoundedQueue&) = delete;
    BoundedQueue& operator=(const BoundedQueue&) = delete;

    BoundedQueue(BoundedQueue&& other) noexcept { take(other); }

    BoundedQueue& operator=(BoundedQueue&& other) noexcept
    {
        if (this != &other) {
            clear();
            take(other);
        }
        return *this;
    }

    [[nodiscard]] bool empty() const noexcept { return size_ == 0; }

    [[nodiscard]] bool full() const noexcept { return size_ == Capacity; }

    [[nodiscard]] std::size_t size() const noexcept { return size_; }

    [[nodiscard]] static constexpr std::size_t capacity() noexcept { return Capacity; }

    [[nodiscard]] bool try_push(T&& value) noexcept
    {
        if (full())
            return false;
        values_[(head_ + size_) % Capacity].emplace(std::move(value));
        ++size_;
        return true;
    }

    [[nodiscard]] std::optional<T> try_pop() noexcept
    {
        if (empty())
            return std::nullopt;
        auto value = std::move(values_[head_]);
        values_[head_].reset();
        head_ = (head_ + 1) % Capacity;
        --size_;
        return value;
    }

    void clear() noexcept
    {
        while (try_pop()) { }
    }

private:
    void take(BoundedQueue& other) noexcept
    {
        while (auto value = other.try_pop()) {
            // Space is guaranteed by equal capacities and an initially empty destination.
            static_cast<void>(try_push(std::move(*value)));
        }
    }

    std::array<std::optional<T>, Capacity> values_{};
    std::size_t head_{};
    std::size_t size_{};
};

} // namespace wiola::core
