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
#include "server.hpp"

#include <boost/asio/ip/tcp.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/websocket.hpp>

#include <optional>
#include <string_view>

namespace wiola::remote::test {
namespace asio = boost::asio;
namespace beast = boost::beast;
using Tcp = asio::ip::tcp;

class Client final {
public:
    explicit Client(const ConnectionInfo& info, std::optional<std::string> origin = {})
        : socket_{io_}
    {
        const auto end = info.url.find('/', 5);
        const auto separator = info.url.rfind(':', end);
        const auto authority = info.url.substr(5, end - 5);
        auto host = info.url.substr(5, separator - 5);
        if (host.front() == '[')
            host = host.substr(1, host.size() - 2);
        const auto port = static_cast<std::uint16_t>(std::stoul(info.url.substr(separator + 1,
            end - separator - 1)));
        socket_.next_layer().connect(Tcp::endpoint{asio::ip::make_address(host), port});
        if (origin) {
            socket_.set_option(beast::websocket::stream_base::decorator(
                [value = *origin](beast::websocket::request_type& request) {
                    request.set(beast::http::field::origin, value);
                }
            ));
        }
        socket_.handshake(authority, "/control");
        socket_.text(true);
    }

    void send(const boost::json::value& request)
    {
        const auto text = boost::json::serialize(request);
        socket_.write(asio::buffer(text));
    }

    boost::json::value receive()
    {
        beast::flat_buffer input;
        socket_.read(input);
        return boost::json::parse(beast::buffers_to_string(input.data()));
    }

    boost::json::value exchange(const boost::json::value& request)
    {
        send(request);
        return receive();
    }

    void text(std::string_view value)
    {
        socket_.text(true);
        socket_.write(asio::buffer(value));
    }

    void binary(std::string_view value)
    {
        socket_.binary(true);
        socket_.write(asio::buffer(value));
        socket_.text(true);
    }

    void drop()
    {
        boost::system::error_code ignored;
        socket_.next_layer().socket().shutdown(Tcp::socket::shutdown_both, ignored);
        socket_.next_layer().socket().close(ignored);
    }

private:
    asio::io_context io_;
    beast::websocket::stream<beast::tcp_stream> socket_;
};

inline boost::json::value opening(const ConnectionInfo& info,
    std::optional<boost::json::object> resume = {})
{
    boost::json::object parameters{
        {"version", protocol_version},
        {"token",   info.token      }
    };
    if (resume)
        parameters["resume"] = *resume;
    return boost::json::object{
        {"jsonrpc", "2.0"                },
        {"id",      "0"                  },
        {"method",  "session.open"       },
        {"params",  std::move(parameters)}
    };
}

inline boost::json::value next_request()
{
    return boost::json::object{
        {"jsonrpc", "2.0"        },
        {"id",      "1"          },
        {"method",  "player.next"}
    };
}

} // namespace wiola::remote::test
