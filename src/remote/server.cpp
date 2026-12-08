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

#include "broker.hpp"
#include "parameters.hpp"
#include "server.hpp"

#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/post.hpp>
#include <boost/asio/steady_timer.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>
#include <boost/beast/websocket.hpp>
#include <boost/uuid/random_generator.hpp>
#include <boost/uuid/uuid_io.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <deque>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <thread>
#include <unordered_map>
#include <utility>

namespace wiola::remote {
namespace {

namespace asio = boost::asio;
namespace beast = boost::beast;
namespace http = beast::http;
namespace websocket = beast::websocket;
using Tcp = asio::ip::tcp;
using Error = boost::system::error_code;
using Packet = std::shared_ptr<const std::string>;

class Peer;

struct NetworkState : std::enable_shared_from_this<NetworkState> {
    NetworkState(std::shared_ptr<SessionBroker> supplied, ServerOptions settings)
        : broker{std::move(supplied)}
        , options{std::move(settings)}
        , acceptor{io}
        , accept_retry{io}
    {
    }

    void accept();
    void remove(std::uint64_t id);
    void close_peers();
    void retire_others(std::uint64_t current, std::string_view client);
    void publish(Packet packet);

    // Context outlives every socket and pending handler during destruction.
    asio::io_context io{1};
    std::shared_ptr<SessionBroker> broker;
    ServerOptions options;
    Tcp::acceptor acceptor;
    asio::steady_timer accept_retry;
    std::atomic<bool> alive{true};
    std::atomic<unsigned> subscribers{};
    std::unordered_map<std::uint64_t, std::shared_ptr<Peer>> peers;
    std::uint64_t next_peer{1};
    std::mutex publish_mutex;
    Packet latest;
    bool publish_posted{};
};

bool equal_token(std::string_view expected, std::string_view supplied) noexcept
{
    if (expected.size() != supplied.size())
        return false;
    unsigned difference{};
    for (std::size_t i = 0; i < expected.size(); ++i)
        difference |=
            static_cast<unsigned char>(expected[i]) ^ static_cast<unsigned char>(supplied[i]);
    return difference == 0;
}

class Peer : public std::enable_shared_from_this<Peer> {
public:
    Peer(std::shared_ptr<NetworkState> state, std::uint64_t id, Tcp::socket socket)
        : state_{state}
        , id_{id}
        , ws_{std::move(socket)}
        , deadline_{state->io}
        , limits_{state->options.limits}
    {
    }

    void start()
    {
        parser_.header_limit(8192);
        parser_.body_limit(0);
        deadline_.expires_after(limits_.handshake_timeout);
        deadline_.async_wait([self = shared_from_this()](Error error) {
            if (!error)
                self->stop();
        });
        beast::get_lowest_layer(ws_).expires_after(limits_.handshake_timeout);
        http::async_read(ws_.next_layer(), input_, parser_,
            [self = shared_from_this()](Error error, std::size_t) { self->upgrade(error); });
    }

    void stop()
    {
        if (closed_)
            return;
        closed_ = true;
        Error ignored;
        deadline_.cancel();
        ws_.next_layer().socket().close(ignored);
        if (const auto state = state_.lock()) {
            if (connection_)
                state->broker->disconnect(*connection_);
            if (subscribed_)
                --state->subscribers;
            state->remove(id_);
        }
        responses_.clear();
        latest_.reset();
    }

    void notify(Packet packet)
    {
        if (closed_ || !subscribed_)
            return;
        if (latest_)
            queued_bytes_ -= latest_->size();
        latest_ = std::move(packet);
        queued_bytes_ += latest_->size();
        if (queued_bytes_ > limits_.queued_bytes)
            return stop();
        write();
    }

    bool holds(std::string_view client) const
    {
        return connection_ && connection_->client == client;
    }

private:
    void upgrade(Error error)
    {
        const auto state = state_.lock();
        if (closed_)
            return;
        if (error || !state || !state->alive)
            return stop();
        const auto& request = parser_.get();
        const auto origin = request.find(http::field::origin);
        if (request.method() != http::verb::get || request.target() != "/control" ||
            !websocket::is_upgrade(request) || input_.size() != 0)
            return stop();
        if (origin != request.end() &&
            std::ranges::none_of(state->options.allowed_origins,
                [&](const auto& allowed) { return allowed == origin->value(); }))
            return stop();

        beast::get_lowest_layer(ws_).expires_never();
        ws_.set_option(websocket::stream_base::timeout{limits_.handshake_timeout,
            limits_.idle_timeout, true});
        ws_.read_message_max(maximum_request_bytes);
        ws_.text(true);
        ws_.async_accept(request, [self = shared_from_this()](Error failure) {
            if (failure)
                self->stop();
            else
                self->read();
        });
    }

    void read()
    {
        if (closed_ || finishing_)
            return;
        ws_.async_read(input_,
            [self = shared_from_this()](Error error, std::size_t) { self->received(error); });
    }

    void received(Error error)
    {
        if (closed_)
            return;
        if (error || !ws_.got_text())
            return stop();
        const auto state = state_.lock();
        if (!state || !state->alive)
            return stop();
        const auto decoded = decode_request(beast::buffers_to_string(input_.data()));
        input_.consume(input_.size());
        if (const auto* fault = std::get_if<Fault>(&decoded)) {
            send(encode_fault(*fault), !connection_);
            if (connection_)
                read();
            return;
        }
        const auto& request = std::get<Request>(decoded);
        if (!connection_)
            return authenticate(request, *state);
        if (request.method == "session.open") {
            send(encode_fault({request.id, -32600, "Session already opened"}));
            return read();
        }
        const bool subscription = request.method == "session.subscribe";
        const auto weak = weak_from_this();
        state->broker->submit(*connection_, request,
            [weak, subscription](SessionBroker::Packet response) {
                const auto peer = weak.lock();
                const auto owner = peer ? peer->state_.lock() : nullptr;
                if (!owner || !owner->alive)
                    return;
                asio::post(owner->io,
                    [weak, subscription, response = std::move(response)]() mutable {
                        if (const auto current = weak.lock()) {
                            current->replied(std::move(response), subscription);
                        }
                    });
            });
    }

    void authenticate(const Request& request, NetworkState& state)
    {
        try {
            if (request.method != "session.open")
                throw Fault{request.id, -32003, "Open an authenticated session first"};
            const Parameters parameters{
                request.parameters, {"version", "token", "resume"}
            };
            if (!equal_token(state.options.token, parameters.text("token")))
                throw Fault{request.id, -32003, "Authentication failed"};
            if (parameters.integer("version") != static_cast<int>(protocol_version))
                throw Fault{request.id, -32008, "Unsupported control protocol version"};

            std::optional<Resume> resume;
            if (const auto* saved = request.parameters.if_contains("resume")) {
                if (!saved->is_object())
                    throw InvalidParameters{};
                const Parameters saved_parameters{
                    saved->as_object(), {"server", "client"}
                };
                resume = Resume{saved_parameters.text("server"), saved_parameters.text("client")};
            }
            const auto opened = state.broker->open(random_identity(), std::move(resume), true);
            if (const auto* fault = std::get_if<Fault>(&opened))
                throw *fault;
            const auto& session = std::get<OpenedSession>(opened);
            connection_ = session.connection;
            state.retire_others(id_, connection_->client);
            deadline_.cancel();
            send(encode_result(request.id, session.description));
            read();
        } catch (const Fault& fault) {
            send(encode_fault(fault), true);
        } catch (const InvalidParameters& failure) {
            send(encode_fault({request.id, -32602, failure.what()}), true);
        }
    }

    void replied(Packet response, bool subscription)
    {
        if (closed_)
            return;
        if (subscription) {
            const auto decoded = boost::json::parse(*response);
            const auto* result = decoded.as_object().if_contains("result");
            if (result && result->is_object()) {
                const auto* value = result->as_object().if_contains("subscribed");
                if (value && value->is_bool() && value->as_bool() != subscribed_) {
                    subscribed_ = value->as_bool();
                    if (const auto state = state_.lock()) {
                        if (subscribed_)
                            ++state->subscribers;
                        else
                            --state->subscribers;
                    }
                }
            }
        }
        send(std::move(response));
        read();
    }

    void send(std::string text, bool finish = false)
    {
        send(std::make_shared<const std::string>(std::move(text)), finish);
    }

    void send(Packet packet, bool finish = false)
    {
        if (closed_)
            return;
        finishing_ = finishing_ || finish;
        if (packet->size() > maximum_response_bytes ||
            queued_bytes_ + packet->size() > limits_.queued_bytes ||
            responses_.size() >= limits_.queued_frames)
            return stop();
        queued_bytes_ += packet->size();
        responses_.push_back(std::move(packet));
        write();
    }

    void write()
    {
        if (closed_ || writing_)
            return;
        if (!responses_.empty()) {
            writing_ = std::move(responses_.front());
            responses_.pop_front();
        } else if (latest_) {
            writing_ = std::exchange(latest_, {});
        } else if (finishing_) {
            ws_.async_close(websocket::close_code::policy_error,
                [self = shared_from_this()](Error) { self->stop(); });
            return;
        } else {
            return;
        }
        ws_.async_write(asio::buffer(*writing_),
            [self = shared_from_this()](Error error, std::size_t) {
                if (self->closed_)
                    return;
                if (error)
                    return self->stop();
                self->queued_bytes_ -= self->writing_->size();
                self->writing_.reset();
                self->write();
            });
    }

    std::weak_ptr<NetworkState> state_;
    std::uint64_t id_;
    websocket::stream<beast::tcp_stream> ws_;
    asio::steady_timer deadline_;
    const ConnectionLimits limits_;
    beast::flat_buffer input_{maximum_request_bytes + 8192};
    http::request_parser<http::empty_body> parser_;
    std::optional<Connection> connection_;
    bool closed_{};
    bool finishing_{};
    bool subscribed_{};
    std::deque<Packet> responses_;
    Packet writing_;
    Packet latest_;
    std::size_t queued_bytes_{};
};

void NetworkState::accept()
{
    if (!alive)
        return;
    acceptor.async_accept([weak = weak_from_this()](Error error, Tcp::socket socket) {
        const auto state = weak.lock();
        if (!state || !state->alive)
            return;
        if (!error && state->peers.size() < SessionBroker::maximum_clients + 2) {
            const auto id = state->next_peer++;
            auto peer = std::make_shared<Peer>(state, id, std::move(socket));
            state->peers.emplace(id, peer);
            peer->start();
        }
        if (!error) {
            state->accept();
        } else if (error != asio::error::operation_aborted) {
            state->accept_retry.expires_after(std::chrono::milliseconds{100});
            state->accept_retry.async_wait([weak](Error failure) {
                if (!failure) {
                    if (const auto owner = weak.lock())
                        owner->accept();
                }
            });
        }
    });
}

void NetworkState::remove(std::uint64_t id)
{
    peers.erase(id);
}

void NetworkState::close_peers()
{
    Error ignored;
    accept_retry.cancel();
    acceptor.close(ignored);
    // stop removes itself; retain a local strong reference through that call.
    while (!peers.empty()) {
        const auto peer = peers.begin()->second;
        peer->stop();
    }
}

void NetworkState::retire_others(std::uint64_t current, std::string_view client)
{
    std::vector<std::shared_ptr<Peer>> retired;
    for (const auto& [id, peer] : peers) {
        if (id != current && peer->holds(client))
            retired.push_back(peer);
    }
    for (const auto& peer : retired)
        peer->stop();
}

void NetworkState::publish(Packet packet)
{
    bool post{};
    {
        const std::lock_guard lock{publish_mutex};
        latest = std::move(packet);
        post = !std::exchange(publish_posted, true);
    }
    if (post) {
        asio::post(io, [weak = weak_from_this()] {
            const auto state = weak.lock();
            if (!state || !state->alive)
                return;
            Packet update;
            {
                const std::lock_guard lock{state->publish_mutex};
                update = std::exchange(state->latest, {});
                state->publish_posted = false;
            }
            // Notification backpressure may retire a peer during iteration.
            std::vector<std::shared_ptr<Peer>> recipients;
            recipients.reserve(state->peers.size());
            for (const auto& [id, peer] : state->peers)
                recipients.push_back(peer);
            for (const auto& peer : recipients)
                peer->notify(update);
        });
    }
}

} // namespace

struct WebSocketServer::Impl {
    explicit Impl(std::shared_ptr<SessionBroker> broker, ServerOptions options)
        : state{std::make_shared<NetworkState>(std::move(broker), std::move(options))}
    {
        if (!state->broker || state->options.allowed_origins.size() > 8)
            throw std::invalid_argument{"Invalid local control dependencies or origins"};
        const auto& limits = state->options.limits;
        if (limits.handshake_timeout.count() <= 0 || limits.idle_timeout.count() <= 0 ||
            limits.queued_bytes < 512 || limits.queued_frames == 0)
            throw std::invalid_argument{"Invalid local control resource limits"};
        if (state->options.token.empty())
            state->options.token = random_identity() + random_identity();
        if (state->options.token.size() < 32 || state->options.token.size() > 256)
            throw std::invalid_argument{"Control token must contain 32 to 256 bytes"};
        for (const auto& origin : state->options.allowed_origins) {
            if (origin.empty() || origin.size() > 1024)
                throw std::invalid_argument{"Invalid allowed browser origin"};
        }
        const auto address = state->options.ipv6
            ? asio::ip::address{asio::ip::address_v6::loopback()}
            : asio::ip::address{asio::ip::address_v4::loopback()};
        const Tcp::endpoint endpoint{address, state->options.port};
        state->acceptor.open(endpoint.protocol());
        state->acceptor.bind(endpoint);
        state->acceptor.listen();
        const auto port = std::to_string(state->acceptor.local_endpoint().port());
        connection = {"ws://" + std::string(state->options.ipv6 ? "[::1]:" : "127.0.0.1:") + port +
                "/control",
            state->options.token, protocol_version};
        state->accept();
        worker = std::thread{[network = state] {
            try {
                network->io.run();
            } catch (...) {
                network->alive = false;
            }
        }};
    }

    ~Impl() { stop(); }

    void stop()
    {
        if (joined)
            return;
        state->alive = false;
        state->io.stop();
        if (worker.joinable())
            worker.join();
        state->close_peers();
        state->io.restart();
        state->io.poll();
        joined = true;
    }

    std::shared_ptr<NetworkState> state;
    ConnectionInfo connection;
    std::thread worker;
    bool joined{};
};

std::string random_identity()
{
    return boost::uuids::to_string(boost::uuids::random_generator{}());
}

WebSocketServer::WebSocketServer(std::shared_ptr<SessionBroker> broker, ServerOptions options)
    : impl_{std::make_unique<Impl>(std::move(broker), std::move(options))}
{
}

WebSocketServer::~WebSocketServer() = default;

ConnectionInfo WebSocketServer::info() const
{
    return impl_->connection;
}

bool WebSocketServer::running() const noexcept
{
    return impl_->state->alive;
}

bool WebSocketServer::has_subscribers() const noexcept
{
    return impl_->state->subscribers != 0;
}

void WebSocketServer::publish(std::string notification)
{
    if (!running() || notification.size() > maximum_response_bytes)
        return;
    impl_->state->publish(std::make_shared<const std::string>(std::move(notification)));
}

void WebSocketServer::stop()
{
    impl_->stop();
}

} // namespace wiola::remote
