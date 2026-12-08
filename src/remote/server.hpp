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

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace wiola::remote {

class SessionBroker;

struct ConnectionLimits {
    std::chrono::milliseconds handshake_timeout{5000};
    std::chrono::milliseconds idle_timeout{30000};
    std::size_t queued_bytes{512 * 1024};
    std::size_t queued_frames{16};
};

struct ServerOptions {
    std::uint16_t port{};
    bool ipv6{};
    std::string token;
    std::vector<std::string> allowed_origins;
    ConnectionLimits limits;
};

struct ConnectionInfo {
    std::string url;
    std::string token;
    std::uint32_t version{};
};

/// Owns only local network I/O; commands remain in the supplied broker's owner-thread queue.
class WebSocketServer final {
public:
    explicit WebSocketServer(std::shared_ptr<SessionBroker> broker, ServerOptions options = {});
    ~WebSocketServer();
    WebSocketServer(const WebSocketServer&) = delete;
    WebSocketServer& operator=(const WebSocketServer&) = delete;

    [[nodiscard]] ConnectionInfo info() const;
    [[nodiscard]] bool running() const noexcept;
    [[nodiscard]] bool has_subscribers() const noexcept;
    void publish(std::string notification);
    void stop();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

[[nodiscard]] std::string random_identity();

} // namespace wiola::remote
