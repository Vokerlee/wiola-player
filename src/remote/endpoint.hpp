/**
 * @file
 * @brief Owner-thread composition of native commands and local network control.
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

#include "server.hpp"

#include <wiola/app/control/player_control.hpp>

#include <chrono>
#include <memory>

namespace wiola::remote {

struct EndpointOptions {
    ServerOptions transport;
    std::chrono::milliseconds state_interval{100};
};

/// The host calls poll on PlayerControl's owner thread, after its normal playback pump.
class PlayerEndpoint final {
public:
    explicit PlayerEndpoint(app::PlayerControl::Handle player, EndpointOptions options = {});
    ~PlayerEndpoint();
    PlayerEndpoint(const PlayerEndpoint&) = delete;
    PlayerEndpoint& operator=(const PlayerEndpoint&) = delete;

    [[nodiscard]] ConnectionInfo info() const;
    /// False means the optional network service stopped; playback remains independent.
    [[nodiscard]] bool poll();
    void stop();

private:
    struct State;
    std::shared_ptr<State> state_;
};

} // namespace wiola::remote
