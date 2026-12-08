#include "broker.hpp"
#include "parameters.hpp"
#include "server.hpp"

#include <boost/asio/ip/tcp.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/websocket.hpp>
#include <gtest/gtest.h>

#include <chrono>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <string_view>
#include <thread>

namespace wiola::remote {
namespace {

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

boost::json::value opening(const ConnectionInfo& info,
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

boost::json::value next_request()
{
    return boost::json::object{
        {"jsonrpc", "2.0"        },
        {"id",      "1"          },
        {"method",  "player.next"}
    };
}

class RemoteSocket : public ::testing::Test {
protected:
    std::shared_ptr<SessionBroker> broker = std::make_shared<SessionBroker>("epoch");
    std::unique_ptr<WebSocketServer> server = std::make_unique<WebSocketServer>(broker);
    int effects{};
    std::function<void()> before_reply;
    std::optional<boost::json::value> reply_override;
    const std::thread::id owner{std::this_thread::get_id()};

    template<typename Ready>
    void pump_until(Ready ready)
    {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{10};
        while (!ready() && std::chrono::steady_clock::now() < deadline) {
            broker->drain([this](const Request& request) {
                EXPECT_EQ(std::this_thread::get_id(), owner);
                if (request.method == "session.subscribe") {
                    const Parameters parameters{request.parameters, {"enabled"}};
                    return encode_result(request.id,
                        boost::json::object{
                            {"subscribed", parameters.flag("enabled")}
                    });
                }
                ++effects;
                if (before_reply)
                    before_reply();
                return encode_result(request.id,
                    reply_override ? *reply_override : boost::json::value{effects});
            });
            std::this_thread::yield();
        }
        if (!ready()) {
            server->stop();
            throw std::runtime_error{"Local socket operation timed out"};
        }
    }

    template<typename T>
    T await(std::future<T>& future)
    {
        pump_until([&] {
            return future.wait_for(std::chrono::seconds{}) == std::future_status::ready;
        });
        return future.get();
    }

    std::unique_ptr<Client> connect(std::optional<std::string> origin = {})
    {
        auto future = std::async(std::launch::async,
            [info = server->info(), origin] { return std::make_unique<Client>(info, origin); });
        return await(future);
    }

    boost::json::value exchange(Client& client, boost::json::value request)
    {
        auto future = std::async(std::launch::async,
            [&client, request = std::move(request)] { return client.exchange(request); });
        return await(future);
    }
};

TEST_F(RemoteSocket, AuthenticatedClientUsesOnlyTheOwnerThreadHandler)
{
    ASSERT_TRUE(server->running());
    EXPECT_TRUE(server->info().url.starts_with("ws://127.0.0.1:"));
    EXPECT_GE(server->info().token.size(), 32);
    auto client = connect();
    const auto hello = exchange(*client, opening(server->info()));
    EXPECT_EQ(hello.at("result").at("server"), "epoch");
    EXPECT_TRUE(hello.at("result").at("resynchronize").as_bool());

    const auto result = exchange(*client, next_request());
    EXPECT_EQ(result.at("id"), "1");
    EXPECT_EQ(result.at("result"), 1);
    EXPECT_EQ(effects, 1);
}

TEST_F(RemoteSocket, InvalidAuthenticationAndProtocolCannotAdmitPlayerCommands)
{
    auto client = connect();
    auto invalid = server->info();
    invalid.token.front() = invalid.token.front() == 'a' ? 'b' : 'a';
    EXPECT_EQ(exchange(*client, opening(invalid)).at("error").at("code"), -32003);

    client = connect();
    EXPECT_EQ(exchange(*client, next_request()).at("error").at("code"), -32003);

    client = connect();
    auto unsupported = opening(server->info());
    unsupported.at("params").as_object()["version"] = protocol_version + 1;
    EXPECT_EQ(exchange(*client, unsupported).at("error").at("code"), -32008);
    EXPECT_EQ(effects, 0);
}

TEST_F(RemoteSocket, TransportRestartPreservesTheJournalAndNeverRepeatsALostReply)
{
    const auto original = server->info();
    auto client = connect();
    const auto hello = exchange(*client, opening(original));
    const boost::json::object resume{
        {"server", hello.at("result").at("server")},
        {"client", hello.at("result").at("client")}
    };
    // Send and apply the command, deliberately never reading its response.
    client->send(next_request());
    pump_until([&] { return effects == 1; });
    server->stop();
    EXPECT_FALSE(server->running());

    ServerOptions options;
    options.token = original.token;
    server = std::make_unique<WebSocketServer>(broker, options);
    client = connect();
    EXPECT_EQ(exchange(*client, opening(server->info(), resume)).at("result").at("last_id"), "1");
    EXPECT_EQ(exchange(*client, next_request()).at("result"), 1);
    EXPECT_EQ(effects, 1);
}

TEST_F(RemoteSocket, AuthorizedResumeReplacesAnOldPhysicalConnection)
{
    auto old = connect();
    const auto hello = exchange(*old, opening(server->info()));
    const boost::json::object resume{
        {"server", hello.at("result").at("server")},
        {"client", hello.at("result").at("client")}
    };

    auto replacement = connect();
    ASSERT_TRUE(
        exchange(*replacement, opening(server->info(), resume)).as_object().contains("result")
    );
    EXPECT_EQ(exchange(*replacement, next_request()).at("result"), 1);
    EXPECT_EQ(effects, 1);
    EXPECT_THROW(exchange(*old, next_request()), boost::system::system_error);
}

TEST_F(RemoteSocket, BrowserOriginsRequireAnExactExplicitAllowlist)
{
    EXPECT_THROW(connect("https://example.invalid"), boost::system::system_error);
    EXPECT_EQ(effects, 0);

    server->stop();
    ServerOptions options;
    options.allowed_origins = {"https://example.invalid"};
    server = std::make_unique<WebSocketServer>(broker, options);
    auto allowed = connect("https://example.invalid");
    EXPECT_TRUE(exchange(*allowed, opening(server->info())).as_object().contains("result"));
}

TEST_F(RemoteSocket, StateSubscriptionsAreExplicitAndNotificationsRemainIndependentOfReplies)
{
    auto client = connect();
    ASSERT_TRUE(exchange(*client, opening(server->info())).as_object().contains("result"));
    boost::json::object subscription{
        {"jsonrpc", "2.0"                                 },
        {"id",      "1"                                   },
        {"method",  "session.subscribe"                   },
        {"params",  boost::json::object{{"enabled", true}}}
    };
    EXPECT_TRUE(exchange(*client, subscription).at("result").at("subscribed").as_bool());
    server->publish(R"({"jsonrpc":"2.0","method":"player.state","params":{"playing":true}})");
    auto future = std::async(std::launch::async, [&] { return client->receive(); });
    const auto notification = await(future);
    EXPECT_EQ(notification.at("method"), "player.state");
    EXPECT_TRUE(notification.at("params").at("playing").as_bool());
    EXPECT_FALSE(notification.as_object().contains("id"));

    subscription["id"] = "2";
    subscription.at("params").as_object()["enabled"] = false;
    EXPECT_FALSE(exchange(*client, subscription).at("result").at("subscribed").as_bool());
}

TEST_F(RemoteSocket, MalformedEnvelopesCannotBecomeUnacknowledgedCommands)
{
    auto client = connect();
    client->text("{");
    auto future = std::async(std::launch::async, [&] { return client->receive(); });
    EXPECT_EQ(await(future).at("error").at("code"), -32700);

    client = connect();
    ASSERT_TRUE(exchange(*client, opening(server->info())).as_object().contains("result"));
    client->text("[]");
    future = std::async(std::launch::async, [&] { return client->receive(); });
    EXPECT_EQ(await(future).at("error").at("code"), -32600);
    EXPECT_EQ(exchange(*client, opening(server->info())).at("error").at("code"), -32600);
    EXPECT_EQ(effects, 0);
}

TEST_F(RemoteSocket, InvalidResumeAndMissingCredentialsCannotAllocateASession)
{
    auto client = connect();
    auto incomplete = opening(server->info());
    incomplete.at("params").as_object().erase("token");
    EXPECT_EQ(exchange(*client, incomplete).at("error").at("code"), -32602);

    client = connect();
    auto invalid = opening(server->info());
    invalid.at("params").as_object()["resume"] = false;
    EXPECT_EQ(exchange(*client, invalid).at("error").at("code"), -32602);

    client = connect();
    const boost::json::object missing{
        {"server", "old-epoch" },
        {"client", "old-client"}
    };
    EXPECT_EQ(exchange(*client, opening(server->info(), missing)).at("error").at("code"), -32005);

    client = connect();
    auto short_token = server->info();
    short_token.token = "invalid";
    EXPECT_EQ(exchange(*client, opening(short_token)).at("error").at("code"), -32003);
}

TEST_F(RemoteSocket, BinaryAndOversizedFramesRetireOnlyTheirConnection)
{
    auto client = connect();
    client->binary("{}");
    auto future = std::async(std::launch::async, [&] { return client->receive(); });
    EXPECT_THROW(await(future), boost::system::system_error);
    EXPECT_TRUE(server->running());

    client = connect();
    ASSERT_TRUE(exchange(*client, opening(server->info())).as_object().contains("result"));
    client->text(std::string(maximum_request_bytes + 1, 'x'));
    future = std::async(std::launch::async, [&] { return client->receive(); });
    EXPECT_THROW(await(future), boost::system::system_error);
    EXPECT_TRUE(server->running());
    EXPECT_EQ(effects, 0);
}

TEST_F(RemoteSocket, OutboundBudgetDisconnectsASlowClientWithoutBlockingTheOwner)
{
    server->stop();
    ServerOptions options;
    options.limits.queued_bytes = 1024;
    server = std::make_unique<WebSocketServer>(broker, options);
    auto client = connect();
    ASSERT_TRUE(exchange(*client, opening(server->info())).as_object().contains("result"));
    reply_override = boost::json::value{std::string(options.limits.queued_bytes + 1, 'x')};
    EXPECT_THROW(exchange(*client, next_request()), boost::system::system_error);
    EXPECT_EQ(effects, 1);
    EXPECT_TRUE(server->running());
}

TEST_F(RemoteSocket, NotificationBackpressureAlsoRetiresOnlyItsConnection)
{
    server->stop();
    ServerOptions options;
    options.limits.queued_bytes = 1024;
    server = std::make_unique<WebSocketServer>(broker, options);
    auto client = connect();
    ASSERT_TRUE(exchange(*client, opening(server->info())).as_object().contains("result"));
    const boost::json::object subscription{
        {"jsonrpc", "2.0"                                 },
        {"id",      "1"                                   },
        {"method",  "session.subscribe"                   },
        {"params",  boost::json::object{{"enabled", true}}}
    };
    ASSERT_TRUE(exchange(*client, subscription).at("result").at("subscribed").as_bool());
    server->publish(boost::json::serialize(boost::json::object{
        {"jsonrpc", "2.0"                                                                 },
        {"method",  "player.state"                                                        },
        {"params",
         boost::json::object{{"title", std::string(options.limits.queued_bytes + 1, 'x')}}}
    }));
    auto future = std::async(std::launch::async, [&] { return client->receive(); });
    EXPECT_THROW(await(future), boost::system::system_error);
    EXPECT_TRUE(server->running());
}

TEST_F(RemoteSocket, IPv6LoopbackUsesAnExplicitBracketedEndpoint)
{
    server->stop();
    ServerOptions options;
    options.ipv6 = true;
    server = std::make_unique<WebSocketServer>(broker, options);
    EXPECT_TRUE(server->info().url.starts_with("ws://[::1]:"));
    auto client = connect();
    EXPECT_TRUE(exchange(*client, opening(server->info())).as_object().contains("result"));
}

TEST(RemoteSocketStartup, InvalidOptionsAndAnOccupiedPortFailBeforeStartingAWorker)
{
    const auto broker = std::make_shared<SessionBroker>("epoch");
    EXPECT_THROW(WebSocketServer(nullptr), std::invalid_argument);
    ServerOptions options;
    options.token = "short";
    EXPECT_THROW(WebSocketServer(broker, options), std::invalid_argument);

    options.token.clear();
    options.allowed_origins = {""};
    EXPECT_THROW(WebSocketServer(broker, options), std::invalid_argument);

    options.allowed_origins.assign(9, "https://example.invalid");
    EXPECT_THROW(WebSocketServer(broker, options), std::invalid_argument);

    asio::io_context io;
    Tcp::acceptor occupied{
        io, Tcp::endpoint{asio::ip::address_v4::loopback(), 0}
    };
    options.allowed_origins.clear();
    options.port = occupied.local_endpoint().port();
    EXPECT_THROW(WebSocketServer(broker, options), boost::system::system_error);
}

TEST_F(RemoteSocket, AuthenticationDeadlineRetiresOnlyTheSilentPeer)
{
    server->stop();
    ServerOptions options;
    options.limits.handshake_timeout = std::chrono::milliseconds{150};
    server = std::make_unique<WebSocketServer>(broker, options);
    auto client = connect();
    auto future = std::async(std::launch::async, [&] { return client->receive(); });

    EXPECT_THROW(await(future), boost::system::system_error);
    EXPECT_TRUE(server->running());

    client = connect();
    EXPECT_TRUE(exchange(*client, opening(server->info())).as_object().contains("result"));
    server->stop();
    server->publish("ignored after stop");
    server->stop();
}

TEST(RemoteSocketStartup, ResourceLimitsAreValidatedBeforeBinding)
{
    const auto broker = std::make_shared<SessionBroker>("epoch");
    ServerOptions options;
    options.limits.handshake_timeout = std::chrono::milliseconds::zero();
    EXPECT_THROW(WebSocketServer(broker, options), std::invalid_argument);

    options.limits = {};
    options.limits.idle_timeout = std::chrono::milliseconds::zero();
    EXPECT_THROW(WebSocketServer(broker, options), std::invalid_argument);

    options.limits = {};
    options.limits.queued_bytes = 511;
    EXPECT_THROW(WebSocketServer(broker, options), std::invalid_argument);

    options.limits = {};
    options.limits.queued_frames = 0;
    EXPECT_THROW(WebSocketServer(broker, options), std::invalid_argument);

    options.limits = {};
    options.token.assign(257, 'x');
    EXPECT_THROW(WebSocketServer(broker, options), std::invalid_argument);

    options.token.clear();
    options.allowed_origins.assign(1, std::string(1025, 'x'));
    EXPECT_THROW(WebSocketServer(broker, options), std::invalid_argument);
}

} // namespace
} // namespace wiola::remote
