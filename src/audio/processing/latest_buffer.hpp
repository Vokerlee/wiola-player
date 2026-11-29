/**
 * @file
 * @brief One second-order section.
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
#include <atomic>
#include <bit>
#include <cstddef>
#include <type_traits>
#include <utility>

namespace wiola::audio {

/// Single-producer/single-consumer latest-value handoff. A published slot is immutable until
/// the consumer's next acquire releases it. Neither role retries, blocks or reclaims a slot.
/// Stop both roles before destruction or moving ownership between threads.
template<typename Value>
class LatestBuffer {
public:
    LatestBuffer() = default;

    explicit LatestBuffer(std::array<Value, 3> slots)
        : slots_{std::move(slots)}
    {
    }

    LatestBuffer(const LatestBuffer&) = delete;
    LatestBuffer& operator=(const LatestBuffer&) = delete;
    LatestBuffer(LatestBuffer&&) = delete;
    LatestBuffer& operator=(LatestBuffer&&) = delete;

    [[nodiscard]] Value& writing() noexcept { return slots_[writer_]; }

    void publish() noexcept
    {
        writer_ = exchange_.exchange(writer_ | pending_flag, std::memory_order_acq_rel) & mask;
    }

    void publish(const Value& value) noexcept(std::is_nothrow_copy_assignable_v<Value>)
    {
        writing() = value;
        publish();
    }

    [[nodiscard]] const Value& acquire() noexcept
    {
        if ((exchange_.load(std::memory_order_acquire) & pending_flag) != 0)
            reader_ = exchange_.exchange(reader_, std::memory_order_acq_rel) & mask;

        return slots_[reader_];
    }

private:
    static_assert(std::atomic<std::size_t>::is_always_lock_free);
    static constexpr std::size_t pending_flag{std::bit_ceil(std::size_t{3})};
    static constexpr std::size_t mask{pending_flag - 1};
    std::array<Value, 3> slots_{};
    std::size_t writer_{0};
    std::size_t reader_{1};
    std::atomic<std::size_t> exchange_{2};
};

} // namespace wiola::audio
