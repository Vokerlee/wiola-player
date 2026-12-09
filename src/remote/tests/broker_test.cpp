#include "broker.hpp"

#include <allocation_failure.hpp>

#include <gtest/gtest.h>

#include <atomic>
#include <future>
#include <stdexcept>
#include <thread>

namespace wiola::remote {
namespace {

class RemoteBroker : public ::testing::Test {
protected:
    SessionBroker broker{"epoch"};
    OpenedSession first = std::get<OpenedSession>(broker.open("client"));
    std::vector<std::string> replies;
    int effects{};

    void submit(std::uint64_t id, std::string method = "player.next")
    {
        broker.submit(first.connection, {id, std::move(method)},
            [this](SessionBroker::Packet value) { replies.push_back(*value); });
    }

    void drain(std::size_t budget = 8)
    {
        broker.drain(
            [this](const Request& request) {
                ++effects;
                return encode_result(request.id, effects);
            },
            budget
        );
    }

    int error() const
    {
        return boost::json::parse(replies.back()).at("error").at("code").as_int64();
    }
};

TEST_F(RemoteBroker, SubscriptionIntentSurvivesOlderRepliesAndConnectionReplacement)
{
    const Request enabled{1, "session.subscribe", {{"enabled", true}}};
    const Request disabled{2, "session.subscribe", {{"enabled", false}}};
    const auto reply = [this](SessionBroker::Packet value) {
        replies.push_back(*value);
    };
    EXPECT_EQ(broker.subscription(first.connection), false);

    broker.submit(first.connection, enabled, reply);
    EXPECT_EQ(broker.subscription(first.connection), true);
    broker.submit(first.connection, disabled, reply);
    EXPECT_EQ(broker.subscription(first.connection), false);
    broker.submit(first.connection, enabled, reply);
    EXPECT_EQ(broker.subscription(first.connection), false);
    EXPECT_TRUE(boost::json::parse(replies.back()).at("result").at("subscribed").as_bool());

    const auto old = first.connection;
    first = std::get<OpenedSession>(broker.open("unused", Resume{"epoch", "client"}, true));
    EXPECT_FALSE(first.subscribed);
    EXPECT_FALSE(broker.subscription(old));
    broker.disconnect(old);
    broker.submit(first.connection, enabled, reply);
    EXPECT_EQ(broker.subscription(first.connection), false);

    broker.submit(first.connection, {3, "session.subscribe", {{"enabled", true}}}, reply);
    broker.submit(first.connection, disabled, reply);
    EXPECT_EQ(broker.subscription(first.connection), true);
    drain();
    EXPECT_EQ(effects, 0);

    broker.close();
    EXPECT_FALSE(broker.subscription(first.connection));
}

TEST_F(RemoteBroker, HistoryEvictionDoesNotForgetTheLatestSubscriptionIntent)
{
    const Request enabled{1, "session.subscribe", {{"enabled", true}}};
    const auto reply = [this](SessionBroker::Packet value) {
        replies.push_back(*value);
    };
    broker.submit(first.connection, enabled, reply);
    for (std::uint64_t id = 2; id <= SessionBroker::maximum_history + 2; ++id)
        broker.submit(first.connection, {id, "session.subscribe", {{"enabled", false}}}, reply);

    broker.submit(first.connection, enabled, reply);
    EXPECT_EQ(error(), -32005);
    EXPECT_EQ(broker.subscription(first.connection), false);
    broker.disconnect(first.connection);
    first = std::get<OpenedSession>(broker.open("unused", Resume{"epoch", "client"}));
    EXPECT_FALSE(first.subscribed);
    EXPECT_EQ(broker.subscription(first.connection), false);
}

TEST_F(RemoteBroker, InvalidSubscriptionIsJournaledWithoutChangingSessionIntent)
{
    const Request invalid{1, "session.subscribe", {{"enabled", "invalid"}}};
    const auto reply = [this](SessionBroker::Packet value) {
        replies.push_back(*value);
    };
    broker.submit(first.connection, invalid, reply);
    EXPECT_EQ(error(), -32602);
    const auto original = replies.back();
    broker.submit(first.connection, invalid, reply);
    EXPECT_EQ(replies.back(), original);
    EXPECT_EQ(broker.subscription(first.connection), false);

    broker.submit(first.connection, {1, "session.subscribe", {{"enabled", true}}}, reply);
    EXPECT_EQ(error(), -32006);
    drain();
    EXPECT_EQ(effects, 0);
    EXPECT_FALSE(broker.subscription({"missing", 1}));
}

#if WIOLA_TEST_ALLOCATOR_REPLACEMENT
TEST(RemoteBrokerAllocation, SubscriptionPreparationCannotPublishAPartialIntent)
{
    bool saw_failure{}, saw_success{};
    for (std::size_t after = 0; after < 64 && !saw_success; ++after) {
        SessionBroker broker{"epoch"};
        const auto opened = std::get<OpenedSession>(broker.open("client"));
        const Request request{1, "session.subscribe", {{"enabled", true}}};
        SessionBroker::Packet response;
        bool failed{};
        try {
            const wiola::testing::AllocationFailure failure{after};
            broker.submit(opened.connection, request,
                [&](SessionBroker::Packet value) { response = std::move(value); });
        } catch (const std::bad_alloc&) {
            failed = true;
        }
        if (failed) {
            saw_failure = true;
            EXPECT_EQ(broker.subscription(opened.connection), false);
            broker.submit(opened.connection, request,
                [&](SessionBroker::Packet value) { response = std::move(value); });
        } else {
            saw_success = true;
        }
        ASSERT_TRUE(response);
        EXPECT_EQ(broker.subscription(opened.connection), true);
        EXPECT_TRUE(boost::json::parse(*response).at("result").at("subscribed").as_bool());
    }
    EXPECT_TRUE(saw_failure);
    EXPECT_TRUE(saw_success);
}
#endif

TEST_F(RemoteBroker, LostReplyIsReplayedAfterReconnectWithoutRepeatingAnEffect)
{
    submit(1);
    broker.disconnect(first.connection);
    drain();
    ASSERT_EQ(effects, 1);
    const auto expected = replies.back();

    const auto resumed = broker.open("unused", Resume{"epoch", "client"});
    first = std::get<OpenedSession>(resumed);
    EXPECT_EQ(first.description.at("last_id"), "1");
    EXPECT_TRUE(first.description.at("resynchronize").as_bool());

    submit(1);
    drain();
    EXPECT_EQ(effects, 1);
    EXPECT_EQ(replies.back(), expected);
}

TEST_F(RemoteBroker, PendingRetriesShareOneAdmissionAndConflictingContentRejects)
{
    submit(1);
    submit(1);
    EXPECT_TRUE(replies.empty());

    submit(1, "player.previous");
    EXPECT_EQ(error(), -32006);
    drain();
    EXPECT_EQ(effects, 1);
    EXPECT_EQ(replies.size(), 2);

    submit(1);
    EXPECT_EQ(effects, 1);
    EXPECT_EQ(boost::json::parse(replies.back()).at("result"), 1);
}

TEST_F(RemoteBroker, EvictedIdsReportUncertaintyAndAreNeverReadmitted)
{
    for (std::size_t id = 1; id <= SessionBroker::maximum_history + 1; ++id) {
        submit(id);
        drain();
    }
    const auto before = effects;

    submit(1);
    EXPECT_EQ(error(), -32005);
    drain();
    EXPECT_EQ(effects, before);
}

TEST_F(RemoteBroker, AFullQueueRejectsBeforeAdvancingTheRequestHighWaterMark)
{
    for (std::size_t id = 1; id <= SessionBroker::maximum_pending; ++id)
        submit(id);
    submit(SessionBroker::maximum_pending + 1);
    EXPECT_EQ(error(), -32002);
    drain(1);
    EXPECT_EQ(effects, 1);

    submit(SessionBroker::maximum_pending + 1);
    drain(SessionBroker::maximum_pending);
    EXPECT_EQ(effects, SessionBroker::maximum_pending + 1);
}

TEST_F(RemoteBroker, ReconnectionRequiresTheSameLiveEpochAndRetiresOldConnectionLeases)
{
    EXPECT_EQ(std::get<Fault>(broker.open("unused", Resume{"old-epoch", "client"})).code, -32005);
    EXPECT_EQ(std::get<Fault>(broker.open("unused", Resume{"epoch", "missing"})).code, -32005);
    EXPECT_EQ(std::get<Fault>(broker.open("unused", Resume{"epoch", "client"})).code, -32007);

    const auto old = first.connection;
    broker.disconnect(old);
    first = std::get<OpenedSession>(broker.open("unused", Resume{"epoch", "client"}));
    broker.disconnect(old);
    broker.submit(old, {1, "player.next"},
        [this](SessionBroker::Packet reply) { replies.push_back(*reply); });
    EXPECT_EQ(error(), -32001);

    submit(1);
    drain();
    EXPECT_EQ(effects, 1);
}

TEST_F(RemoteBroker, ClientCapacityNeverEvictsConnectedOrPendingSessions)
{
    submit(1);
    broker.disconnect(first.connection);
    for (std::size_t i = 1; i < SessionBroker::maximum_clients; ++i)
        ASSERT_TRUE(
            std::holds_alternative<OpenedSession>(broker.open("client-" + std::to_string(i)))
        );
    EXPECT_EQ(std::get<Fault>(broker.open("overflow")).code, -32002);

    drain();
    EXPECT_TRUE(std::holds_alternative<OpenedSession>(broker.open("replacement")));
    EXPECT_EQ(std::get<Fault>(broker.open("unused", Resume{"epoch", "client"})).code, -32005);
}

TEST_F(RemoteBroker, GlobalReplyMemoryIsBoundedIndependentlyOfEntryCount)
{
    for (std::uint64_t id = 1; id <= 24; ++id) {
        submit(id);
        broker.drain([](const Request& request) {
            return encode_result(request.id, boost::json::value{std::string(200000, 'x')});
        });
    }
    submit(1);
    EXPECT_EQ(error(), -32005);

    submit(24);
    EXPECT_EQ(boost::json::parse(replies.back()).at("result").as_string().size(), 200000);
}

TEST_F(RemoteBroker, HandlerFailureAndOversizedRepliesRemainCachedOutcomes)
{
    submit(1);
    broker.drain([this](const Request&) -> std::string {
        ++effects;
        throw std::runtime_error{"store threw after the effect"};
    });
    EXPECT_EQ(error(), -32603);
    submit(1);
    drain();
    EXPECT_EQ(effects, 1);
    EXPECT_EQ(error(), -32603);

    submit(2);
    broker.drain([](const Request&) { return std::string(maximum_response_bytes + 1, 'x'); });
    EXPECT_EQ(error(), -32004);
}

TEST_F(RemoteBroker, ExplicitCloseCancelsQueuedCommandsAndRefusesAdmission)
{
    submit(1);
    broker.close();
    EXPECT_EQ(error(), -32001);
    drain();
    EXPECT_EQ(effects, 0);
    submit(2);
    EXPECT_EQ(error(), -32001);
    EXPECT_EQ(std::get<Fault>(broker.open("later")).code, -32001);
}

TEST_F(RemoteBroker, InvalidAdmissionAndClientIdentitiesDoNotConsumeARequestId)
{
    EXPECT_EQ(std::get<Fault>(broker.open("")).code, -32602);
    EXPECT_EQ(std::get<Fault>(broker.open(std::string(129, 'x'))).code, -32602);
    EXPECT_EQ(std::get<Fault>(broker.open("client")).code, -32602);
    submit(0);
    EXPECT_EQ(error(), -32600);

    Request oversized{1, "player.next", {{"padding", std::string(maximum_request_bytes, 'x')}}};
    broker.submit(first.connection, std::move(oversized),
        [this](SessionBroker::Packet value) { replies.push_back(*value); });
    EXPECT_EQ(error(), -32600);
    submit(1);
    drain();
    EXPECT_EQ(effects, 1);
}

TEST_F(RemoteBroker, RunningAndQueuedCommandsShareThePerClientPendingLimit)
{
    for (std::size_t id = 1; id <= SessionBroker::maximum_history; ++id)
        submit(id);
    broker.drain(
        [&](const Request& request) {
            submit(SessionBroker::maximum_history + 1);
            EXPECT_EQ(error(), -32002);
            return encode_result(request.id, true);
        },
        1
    );

    submit(SessionBroker::maximum_history + 1);
    drain(SessionBroker::maximum_history);
    EXPECT_EQ(effects, SessionBroker::maximum_history);
}

#if WIOLA_TEST_ALLOCATOR_REPLACEMENT
TEST(RemoteBrokerAllocation, FailedAdmissionCanBeRetriedWithoutLosingOrDuplicatingWork)
{
    bool observed_failure{};
    bool completed{};
    for (std::size_t after = 0; after < 128 && !completed; ++after) {
        SessionBroker broker{"epoch"};
        const auto opened = std::get<OpenedSession>(broker.open("client"));
        for (std::uint64_t id = 1; id < SessionBroker::maximum_history; ++id)
            broker.submit(opened.connection, {id, "player.next"}, {});

        Request request{SessionBroker::maximum_history, "player.next"};
        bool failed{};
        {
            const wiola::testing::AllocationFailure failure{after};
            try {
                broker.submit(opened.connection, std::move(request), {});
            } catch (const std::bad_alloc&) {
                failed = true;
            }
        }
        int effects{};
        const auto execute = [&](const Request& value) {
            ++effects;
            return encode_result(value.id, true);
        };
        broker.drain(execute, SessionBroker::maximum_history);
        EXPECT_EQ(effects, SessionBroker::maximum_history - (failed ? 1 : 0));
        if (failed) {
            observed_failure = true;
            broker.submit(opened.connection, {SessionBroker::maximum_history, "player.next"}, {});
            broker.drain(execute);
            EXPECT_EQ(effects, SessionBroker::maximum_history);
        } else {
            completed = true;
        }
    }
    EXPECT_TRUE(observed_failure);
    EXPECT_TRUE(completed);
}
#endif

TEST_F(RemoteBroker, CachedRepliesShareImmutableStorageAndSurviveOwnerRetirement)
{
    SessionBroker::Packet retained;
    broker.submit(first.connection, {1, "player.next"},
        [&](SessionBroker::Packet packet) { retained = std::move(packet); });
    drain();
    ASSERT_TRUE(retained);
    const auto* original = retained.get();
    SessionBroker::Packet replay;
    broker.submit(first.connection, {1, "player.next"},
        [&](SessionBroker::Packet packet) { replay = std::move(packet); });
    EXPECT_EQ(original, replay.get());
    EXPECT_EQ(effects, 1);
    broker.close();
    EXPECT_EQ(boost::json::parse(*retained).at("result"), 1);
}

TEST(RemoteBrokerPackets, DeliveredPacketSurvivesItsOwner)
{
    auto broker = std::make_unique<SessionBroker>("epoch");
    const auto client = std::get<OpenedSession>(broker->open("client"));
    SessionBroker::Packet retained;
    broker->submit(client.connection, {1, "player.next"},
        [&](SessionBroker::Packet packet) { retained = std::move(packet); });
    broker->drain([](const Request& request) { return encode_result(request.id, true); });
    broker.reset();
    ASSERT_TRUE(retained);
    EXPECT_TRUE(boost::json::parse(*retained).at("result").as_bool());
}

#if WIOLA_TEST_ALLOCATOR_REPLACEMENT
TEST(RemoteBrokerPackets, PublicationAndOwnerRetirementNeedNoAllocationAfterTheEffect)
{
    auto broker = std::make_unique<SessionBroker>("epoch");
    const auto client = std::get<OpenedSession>(broker->open("client"));
    SessionBroker::Packet retained;
    broker->submit(client.connection, {1, "player.next"},
        [&](SessionBroker::Packet packet) { retained = std::move(packet); });
    std::optional<wiola::testing::AllocationFailure> fail;
    broker->drain([&](const Request& request) {
        auto response = encode_result(request.id, true);
        fail.emplace(0);
        broker.reset();
        return response;
    });
    fail.reset();
    ASSERT_TRUE(retained);
    EXPECT_TRUE(boost::json::parse(*retained).at("result").as_bool());
}
#endif

TEST(RemoteBrokerLifetime, OwnerRetirementDuringExecutionDoesNotRunFurtherCommands)
{
    auto broker = std::make_unique<SessionBroker>("epoch");
    const auto opened = std::get<OpenedSession>(broker->open("client"));
    int effects{};
    int replies{};
    for (std::uint64_t id = 1; id <= 2; ++id)
        broker->submit(opened.connection, {id, "player.next"},
            [&](SessionBroker::Packet) { ++replies; });

    broker->drain([&](const Request& request) {
        ++effects;
        broker.reset();
        return encode_result(request.id, true);
    });
    EXPECT_FALSE(broker);
    EXPECT_EQ(effects, 1);
    EXPECT_EQ(replies, 1);
}

TEST(RemoteBrokerThreads, NetworkThreadsOnlyAdmitWorkAndOwnerDrainsABoundedBatch)
{
    SessionBroker broker{"epoch"};
    std::vector<OpenedSession> clients;
    for (std::size_t i = 0; i < SessionBroker::maximum_clients; ++i)
        clients.push_back(std::get<OpenedSession>(broker.open(std::to_string(i))));

    std::atomic<int> replies{};
    std::vector<std::future<void>> workers;
    for (const auto& client : clients) {
        workers.push_back(std::async(std::launch::async, [&, connection = client.connection] {
            for (std::uint64_t id = 1; id <= 4; ++id)
                broker.submit(connection, {id, "player.next"},
                    [&](SessionBroker::Packet) { ++replies; });
        }));
    }
    for (auto& worker : workers)
        worker.get();
    const auto owner = std::this_thread::get_id();
    const auto execute = [&](const Request& request) {
        EXPECT_EQ(std::this_thread::get_id(), owner);
        return encode_result(request.id, true);
    };
    broker.drain(execute, 2);
    EXPECT_EQ(replies, 2);
    broker.drain(execute, SessionBroker::maximum_pending);
    EXPECT_EQ(replies, SessionBroker::maximum_pending);
}

} // namespace
} // namespace wiola::remote
