/**
 * @file
 * @brief Application-owned control facade and owned listener state.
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

#include "control_types.hpp"

#include <functional>
#include <memory>

namespace wiola::app {

/// Scoped owner-thread delivery; one bounded publication per host synchronization.
class ControlObservers final {
    struct Slot;
    struct State;

public:
    static constexpr std::size_t capacity{64};
    using Observer = std::function<void(const ControlObservation&)>;

    class Subscription final {
    public:
        Subscription() noexcept = default;
        ~Subscription();
        Subscription(Subscription&&) noexcept;
        Subscription& operator=(Subscription&&) noexcept;
        Subscription(const Subscription&) = delete;
        Subscription& operator=(const Subscription&) = delete;
        void reset() noexcept;

    private:
        friend class ControlObservers;
        explicit Subscription(std::shared_ptr<Slot> slot);
        std::shared_ptr<Slot> slot_;
    };

    ControlObservers();
    ~ControlObservers();
    ControlObservers(const ControlObservers&) = delete;
    ControlObservers& operator=(const ControlObservers&) = delete;
    [[nodiscard]] Subscription observe(Observer observer);
    void publish(ControlObservation value);
    [[nodiscard]] bool has_observers() const noexcept;

private:
    std::shared_ptr<State> state_;
};

} // namespace wiola::app
