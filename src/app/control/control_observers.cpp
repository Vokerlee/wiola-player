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

#include "control_observers.hpp"

#include <wiola/foundation/shared_callback.hpp>

#include <algorithm>
#include <cassert>
#include <exception>
#include <map>
#include <stdexcept>
#include <thread>
#include <utility>

namespace wiola::app {

struct ControlObservers::Slot {
    core::SharedCallback<void(const ControlObservation&)> observer;
    const std::thread::id thread{std::this_thread::get_id()};
};

struct ControlObservers::State {
    std::map<std::uint64_t, std::weak_ptr<Slot>> observers;
    const std::thread::id thread{std::this_thread::get_id()};
    std::uint64_t next{};
    bool active{true};
    bool publishing{false};
};

ControlObservers::Subscription::Subscription(std::shared_ptr<Slot> slot)
    : slot_{std::move(slot)}
{
}

ControlObservers::Subscription::~Subscription()
{
    reset();
}

ControlObservers::Subscription::Subscription(Subscription&&) noexcept = default;

ControlObservers::Subscription&
ControlObservers::Subscription::operator=(Subscription&& other) noexcept
{
    if (this != &other) {
        reset();
        slot_ = std::move(other.slot_);
    }
    return *this;
}

void ControlObservers::Subscription::reset() noexcept
{
    assert(!slot_ || slot_->thread == std::this_thread::get_id());
    slot_.reset();
}

ControlObservers::ControlObservers()
    : state_{std::make_shared<State>()}
{
}

ControlObservers::~ControlObservers()
{
    assert(state_->thread == std::this_thread::get_id());
    state_->active = false;
}

ControlObservers::Subscription ControlObservers::observe(Observer observer)
{
    assert(state_->thread == std::this_thread::get_id());
    if (!observer)
        throw std::invalid_argument{"a control observer must be callable"};

    std::erase_if(state_->observers, [](const auto& entry) { return entry.second.expired(); });
    if (state_->observers.size() == capacity)
        throw std::length_error{"control observer capacity reached"};

    auto slot = std::make_shared<Slot>(core::SharedCallback<void(const ControlObservation&)>{
        std::move(observer)});
    state_->observers.emplace(++state_->next, slot);
    return Subscription{std::move(slot)};
}

bool ControlObservers::has_observers() const noexcept
{
    assert(state_->thread == std::this_thread::get_id());
    return std::ranges::any_of(state_->observers,
        [](const auto& entry) { return !entry.second.expired(); });
}

void ControlObservers::publish(ControlObservation value)
{
    const auto state = state_;
    assert(state->thread == std::this_thread::get_id());
    if (state->publishing)
        return;

    state->publishing = true;

    struct Finish {
        State& state;

        ~Finish() { state.publishing = false; }
    } finish{*state};

    const auto last = state->next;
    std::exception_ptr failure;
    for (auto found = state->observers.begin();
        state->active && found != state->observers.end() && found->first <= last;) {
        const auto id = found->first;
        if (const auto slot = found->second.lock()) {
            try {
                slot->observer(value);
            } catch (...) {
                if (!failure)
                    failure = std::current_exception();
            }
        }
        found = state->observers.upper_bound(id);
    }

    if (failure)
        std::rethrow_exception(failure);
}

} // namespace wiola::app
