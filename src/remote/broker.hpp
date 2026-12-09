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

#include <functional>
#include <memory>

namespace wiola::remote {

struct Resume {
    std::string server;
    std::string client;
};

struct Connection {
    std::string client;
    std::uint64_t generation{};
};

struct OpenedSession {
    Connection connection;
    boost::json::object description;
    bool subscribed{};
};

/// Session operations are thread-safe; only drain belongs to the native owner thread.
class SessionBroker final {
public:
    using Packet = std::shared_ptr<const std::string>;
    using Reply = std::function<void(Packet)>;
    using Execute = std::function<std::string(const Request&)>;
    static constexpr std::size_t maximum_clients{8};
    static constexpr std::size_t maximum_pending{32};
    static constexpr std::size_t maximum_history{32};
    static constexpr std::size_t maximum_history_bytes{4 * 1024 * 1024};

    explicit SessionBroker(std::string epoch);
    ~SessionBroker();
    SessionBroker(const SessionBroker&) = delete;
    SessionBroker& operator=(const SessionBroker&) = delete;

    [[nodiscard]] std::variant<OpenedSession, Fault> open(std::string fresh_id,
        std::optional<Resume> resume = {}, bool replace_connected = false);
    [[nodiscard]] std::optional<bool> subscription(const Connection& connection) const;
    void disconnect(const Connection& connection);
    void submit(const Connection& connection, Request request, Reply reply);
    void drain(const Execute& execute, std::size_t budget = 8);
    void close();

private:
    void retire(bool notify);
    struct State;
    std::shared_ptr<State> state_;
};

} // namespace wiola::remote
