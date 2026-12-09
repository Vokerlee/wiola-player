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

#include <wiola/foundation/bounded_queue.hpp>

#include <algorithm>
#include <cassert>
#include <deque>
#include <limits>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

namespace wiola::remote {

struct SessionBroker::State {
    struct Entry {
        Request request;
        Reply reply;
        Packet response;
        Packet unknown_response;
        Packet oversized_response;
        Packet cancelled_response;
        std::shared_ptr<std::string> storage;
        std::size_t bytes{};
        std::uint64_t order{};

        Packet run(const Execute& execute) noexcept
        {
            try {
                *storage = execute(request);
                if (storage->size() > maximum_response_bytes) {
                    storage.reset();
                    return std::move(oversized_response);
                }
                return std::move(storage);
            } catch (...) {
                storage.reset();
                return std::move(unknown_response);
            }
        }
    };

    struct Client {
        std::string id;
        std::uint64_t high_water{};
        std::uint64_t connection{};
        bool subscribed{};
        std::deque<std::shared_ptr<Entry>> history;
    };

    struct Pending {
        std::shared_ptr<Client> client;
        std::shared_ptr<Entry> entry;
    };

    explicit State(std::string id)
        : epoch{std::move(id)}
    {
    }

    std::shared_ptr<Client> find(std::string_view id)
    {
        const auto found =
            std::ranges::find_if(clients, [id](const auto& client) { return client->id == id; });
        return found == clients.end() ? nullptr : *found;
    }

    bool pending(const Client& client) const
    {
        return std::ranges::any_of(client.history,
            [](const auto& entry) { return !entry->response; });
    }

    void trim()
    {
        while (history_bytes > maximum_history_bytes) {
            std::shared_ptr<Client> oldest_client;
            std::shared_ptr<Entry> oldest;
            for (const auto& client : clients) {
                for (const auto& entry : client->history) {
                    if (entry->response && (!oldest || entry->order < oldest->order)) {
                        oldest = entry;
                        oldest_client = client;
                    }
                }
            }
            // Pending request bytes alone cannot exhaust this budget. Completion made us
            // exceed it, so at least that completed entry is available to evict.
            assert(oldest);
            history_bytes -= oldest->bytes;
            std::erase(oldest_client->history, oldest);
        }
    }

    Packet admit(const Connection& connection, Request request, Reply& reply, Reply& retired);

    std::mutex mutex;
    const std::string epoch;
    const std::thread::id owner{std::this_thread::get_id()};
    bool accepting{true};
    std::uint64_t next_connection{1};
    std::uint64_t next_order{1};
    std::size_t history_bytes{};
    std::vector<std::shared_ptr<Client>> clients;
    core::BoundedQueue<Pending, maximum_pending> queue;
};

SessionBroker::SessionBroker(std::string epoch)
    : state_{std::make_shared<State>(std::move(epoch))}
{
}

SessionBroker::~SessionBroker()
{
    retire(false);
}

std::variant<OpenedSession, Fault> SessionBroker::open(std::string fresh_id,
    std::optional<Resume> resume, bool replace_connected)
{
    const auto state = state_;
    const std::lock_guard lock{state->mutex};
    if (!state->accepting)
        return Fault{0, -32001, "Control service stopped"};

    auto client = resume ? state->find(resume->client) : nullptr;
    if (resume && (resume->server != state->epoch || !client))
        return Fault{0, -32005, "Prior session unavailable; command outcomes are unknown"};
    if (client && client->connection && !replace_connected)
        return Fault{0, -32007, "Client already connected"};

    if (!client) {
        if (fresh_id.empty() || fresh_id.size() > 128 || state->find(fresh_id))
            return Fault{0, -32602, "Invalid fresh client identity"};
        if (state->clients.size() == maximum_clients) {
            const auto retired = std::ranges::find_if(state->clients, [&](const auto& record) {
                return !record->connection && !state->pending(*record);
            });
            if (retired == state->clients.end())
                return Fault{0, -32002, "Client capacity reached"};
            for (const auto& entry : (*retired)->history)
                state->history_bytes -= entry->bytes;
            state->clients.erase(retired);
        }
        client = std::make_shared<State::Client>();
        client->id = std::move(fresh_id);
        state->clients.push_back(client);
    }
    OpenedSession opened{
        {client->id, state->next_connection},
        {{"version", protocol_version}, {"server", state->epoch}, {"client", client->id},
         {"last_id", std::to_string(client->high_water)}, {"resynchronize", true}},
        client->subscribed
    };
    client->connection = state->next_connection++;
    return opened;
}

std::optional<bool> SessionBroker::subscription(const Connection& connection) const
{
    const auto state = state_;
    const std::lock_guard lock{state->mutex};
    const auto client = state->find(connection.client);
    if (!state->accepting || !client || client->connection != connection.generation)
        return {};
    return client->subscribed;
}

void SessionBroker::disconnect(const Connection& connection)
{
    const auto state = state_;
    const std::lock_guard lock{state->mutex};
    const auto client = state->find(connection.client);
    if (client && client->connection == connection.generation)
        client->connection = 0;
}

SessionBroker::Packet SessionBroker::State::admit(const Connection& connection, Request request,
    Reply& reply, Reply& retired)
{
    const auto fail = [&](int code, std::string message) {
        return std::make_shared<const std::string>(encode_fault({request.id, code,
            std::move(message)}));
    };
    const auto client = find(connection.client);
    if (!accepting || !client || client->connection != connection.generation)
        return fail(-32001, "Control connection retired");
    if (!request.id)
        return fail(-32600, "Session opening cannot be submitted as a command");

    const auto found = std::ranges::find_if(client->history,
        [&](const auto& entry) { return entry->request.id == request.id; });
    if (found != client->history.end()) {
        const auto& entry = *found;
        if (entry->request.method != request.method ||
            entry->request.parameters != request.parameters)
            return fail(-32006, "Request ID reused with different content");
        if (entry->response)
            return entry->response;
        retired = std::exchange(entry->reply, std::move(reply));
        return {};
    }
    if (request.id <= client->high_water)
        return fail(-32005, "Reply no longer retained; command outcome unknown");
    const bool session_command = request.method == "session.subscribe";
    if (!session_command && queue.size() == maximum_pending)
        return fail(-32002, "Command queue is full; request was not admitted");

    if (client->history.size() == maximum_history) {
        const auto old = std::ranges::find_if(client->history,
            [](const auto& entry) { return static_cast<bool>(entry->response); });
        if (old == client->history.end())
            return fail(-32002, "Client has too many pending commands");
        history_bytes -= (*old)->bytes;
        client->history.erase(old);
    }

    auto entry = std::make_shared<Entry>();
    entry->bytes = request.method.size() + boost::json::serialize(request.parameters).size();
    if (entry->bytes > maximum_request_bytes)
        return fail(-32600, "Request exceeds the byte limit");
    std::optional<bool> subscription_change;
    if (session_command) {
        try {
            const Parameters parameters{request.parameters, {"enabled"}};
            subscription_change = parameters.flag("enabled");
            entry->response = std::make_shared<const std::string>(encode_result(request.id,
                boost::json::object{
                    {"subscribed", *subscription_change}
            }));
        } catch (const InvalidParameters& error) {
            entry->response = fail(-32602, error.what());
        }
        entry->bytes += entry->response->size();
    } else {
        // Allocate fallback results before admission, never after a potentially applied effect.
        entry->unknown_response = fail(-32603, "Outcome unknown; query current state");
        entry->oversized_response = fail(-32004, "Response exceeds the byte limit");
        entry->cancelled_response = fail(-32001, "Control service stopped before execution");
        entry->storage = std::make_shared<std::string>();
        entry->reply = std::move(reply);
    }
    entry->request = std::move(request);
    entry->order = next_order++;
    // Complete the only remaining allocation before publishing to the fixed-capacity queue.
    client->history.push_back(entry);
    if (session_command) {
        // The logical session owns this intent, independently of any retained old reply.
        if (subscription_change)
            client->subscribed = *subscription_change;
    } else {
        const bool admitted = queue.try_push(Pending{client, entry});
        assert(admitted);
        static_cast<void>(admitted);
    }
    // Publication cannot throw, so there is no partially admitted state to roll back.
    history_bytes += entry->bytes;
    client->high_water = entry->request.id;
    trim();
    return entry->response;
}

void SessionBroker::submit(const Connection& connection, Request request, Reply reply)
{
    const auto state = state_;
    Packet immediate;
    Reply retired;
    {
        const std::lock_guard lock{state->mutex};
        immediate = state->admit(connection, std::move(request), reply, retired);
    }
    if (immediate && reply)
        reply(std::move(immediate));
}

void SessionBroker::drain(const Execute& execute, std::size_t budget)
{
    const auto state = state_;
    assert(state->owner == std::this_thread::get_id());
    for (std::size_t index = 0; index < budget; ++index) {
        State::Pending pending;
        {
            const std::lock_guard lock{state->mutex};
            if (!state->accepting || state->queue.empty())
                break;
            pending = std::move(*state->queue.try_pop());
        }
        auto response = pending.entry->run(execute);

        Reply reply;
        {
            const std::lock_guard lock{state->mutex};
            pending.entry->bytes += response->size();
            state->history_bytes += response->size();
            pending.entry->response = std::move(response);
            reply = std::exchange(pending.entry->reply, {});
            state->trim();
        }
        if (reply)
            reply(pending.entry->response);
    }
}

void SessionBroker::close()
{
    retire(true);
}

void SessionBroker::retire(bool notify)
{
    const auto state = state_;
    core::BoundedQueue<State::Pending, maximum_pending> retired;
    {
        const std::lock_guard lock{state->mutex};
        state->accepting = false;
        retired = std::move(state->queue);
    }
    while (auto pending = retired.try_pop()) {
        auto reply = std::exchange(pending->entry->reply, {});
        if (notify && reply)
            reply(pending->entry->cancelled_response);
    }
}

} // namespace wiola::remote
