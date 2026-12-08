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

#include "broker.hpp"
#include "dispatcher.hpp"
#include "endpoint.hpp"
#include "parameters.hpp"

#include <stdexcept>
#include <utility>

namespace wiola::remote {

struct PlayerEndpoint::State {
    State(app::PlayerControl::Handle supplied, EndpointOptions options)
        : player{std::move(supplied)}
        , interval{options.state_interval}
    {
        if (!player.get() || interval.count() <= 0)
            throw std::invalid_argument{"Invalid native control owner or state cadence"};
        broker = std::make_shared<SessionBroker>(random_identity());
        transport = std::make_unique<WebSocketServer>(broker, std::move(options.transport));
    }

    void close()
    {
        if (std::exchange(closed, true))
            return;
        transport->stop();
        broker->close();
    }

    app::PlayerControl::Handle player;
    std::chrono::milliseconds interval;
    std::shared_ptr<SessionBroker> broker;
    std::unique_ptr<WebSocketServer> transport;
    std::chrono::steady_clock::time_point next_state{};
    std::string last_state;
    bool closed{};
};

PlayerEndpoint::PlayerEndpoint(app::PlayerControl::Handle player, EndpointOptions options)
    : state_{std::make_shared<State>(std::move(player), std::move(options))}
{
}

PlayerEndpoint::~PlayerEndpoint()
{
    stop();
}

ConnectionInfo PlayerEndpoint::info() const
{
    return state_->transport->info();
}

bool PlayerEndpoint::poll()
{
    const auto state = state_;
    if (state->closed || !state->transport->running())
        return false;

    state->broker->drain([player = state->player](const Request& request) {
        if (request.method == "session.subscribe") {
            try {
                const Parameters parameters{request.parameters, {"enabled"}};
                return encode_result(request.id,
                    boost::json::object{
                        {"subscribed", parameters.flag("enabled")}
                });
            } catch (const InvalidParameters& error) {
                return encode_fault({request.id, -32602, error.what()});
            }
        }
        return dispatch(player, request);
    });
    // Native handlers can retire the entire application. Retain only owned state across them.
    if (state->closed)
        return false;
    const auto* player = state->player.get();
    if (!player) {
        state->close();
        return false;
    }
    if (!state->transport->has_subscribers()) {
        state->last_state.clear();
        return state->transport->running();
    }
    const auto now = std::chrono::steady_clock::now();
    if (now >= state->next_state) {
        state->next_state = now + state->interval;
        auto presentation = state_value(player->state());
        auto value = boost::json::serialize(presentation);
        if (value != state->last_state) {
            state->last_state = value;
            state->transport->publish(boost::json::serialize(boost::json::object{
                {"jsonrpc", "2.0"                  },
                {"method",  "player.state"         },
                {"params",  std::move(presentation)}
            }));
        }
    }
    return state->transport->running();
}

void PlayerEndpoint::stop()
{
    state_->close();
}

} // namespace wiola::remote
