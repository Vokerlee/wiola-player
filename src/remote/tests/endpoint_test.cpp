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

#include "endpoint.hpp"
#include "wire_client.hpp"

#include <allocation_failure.hpp>
#include <app/control/tests/support.hpp>
#include <wiola/app/playback/equalizer_control.hpp>

#include <future>
#include <thread>

namespace wiola::remote {
namespace {

using namespace test;
using namespace app::test;

class RemoteEndpoint : public PlayerControlTest {
protected:
    std::unique_ptr<app::PlayerControl> player =
        std::make_unique<app::PlayerControl>(playback, volume);
    std::unique_ptr<PlayerEndpoint> endpoint = std::make_unique<PlayerEndpoint>(player->handle());

    template<typename T>
    T await(std::future<T>& result)
    {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{10};
        while (result.wait_for(std::chrono::seconds{}) != std::future_status::ready) {
            if (std::chrono::steady_clock::now() >= deadline) {
                if (endpoint)
                    endpoint->stop();
                throw std::runtime_error{"Native endpoint did not complete"};
            }
            if (endpoint)
                static_cast<void>(endpoint->poll());
            std::this_thread::yield();
        }
        return result.get();
    }

    std::unique_ptr<Client> connect()
    {
        auto result = std::async(std::launch::async, [info = endpoint->info()] {
            auto client = std::make_unique<Client>(info);
            const auto response = client->exchange(opening(info));
            if (!response.as_object().contains("result"))
                throw std::runtime_error{"Native endpoint authentication failed"};
            return client;
        });
        return await(result);
    }

    boost::json::value call(Client& client, std::uint64_t id, std::string method,
        boost::json::object parameters = {})
    {
        auto result = std::async(std::launch::async,
            [&client, id, method = std::move(method), parameters = std::move(parameters)] {
                return client.exchange(boost::json::object{
                    {"jsonrpc", "2.0"             },
                    {"id",      std::to_string(id)},
                    {"method",  method            },
                    {"params",  parameters        }
                });
            });
        return await(result);
    }
};

#if WIOLA_TEST_ALLOCATOR_REPLACEMENT
TEST_F(RemoteEndpoint, IdleOwnerPollingDoesNotAllocate)
{
    bool running = true;

    {
        wiola::testing::AllocationFailure failure{0};

        for (unsigned poll = 0; poll < 128 && running; ++poll)
            running = endpoint->poll();
    }

    EXPECT_TRUE(running);
}
#endif

TEST_F(RemoteEndpoint, WireCommandsMutateOnlyTheExistingNativeOwner)
{
    ASSERT_TRUE(load(playback));
    auto client = connect();
    EXPECT_TRUE(call(*client, 1, "player.play").at("result").at("changed").as_bool());
    EXPECT_TRUE(playback.playing());
    EXPECT_TRUE(call(*client, 2, "player.pause").at("result").at("changed").as_bool());
    EXPECT_FALSE(playback.playing());

    const auto state = call(*client, 3, "player.state").at("result");
    EXPECT_EQ(state.at("state"), "paused");
    EXPECT_TRUE(state.at("installed").is_object());
    EXPECT_EQ(call(*client, 4, "player.volume",
                  {
                      {"position", 37}
    })
                  .at("result")
                  .at("changed"),
        true);
    EXPECT_EQ(volume.position(), 37);

    endpoint->stop();
    endpoint->stop();
    EXPECT_FALSE(endpoint->poll());
    EXPECT_FALSE(playback.playing());
    EXPECT_TRUE(player->state().accepting);
}

TEST_F(RemoteEndpoint, NativeNavigationRetainsDuplicateSuppression)
{
    static_cast<void>(playback.open({
        {"test", "first",  "First" },
        {"test", "second", "Second"},
        {"test", "third",  "Third" }
    }));
    ASSERT_TRUE(complete_load(playback));
    auto client = connect();
    const auto first = call(*client, 1, "player.next");
    ASSERT_TRUE(complete_load(playback));
    EXPECT_EQ(playback.snapshot().track.label(), "Second");
    EXPECT_EQ(call(*client, 1, "player.next"), first);
    EXPECT_EQ(playback.snapshot().track.label(), "Second");
}

TEST_F(RemoteEndpoint, WireClientCanDiscoverAndSelectNativePresets)
{
    app::EqualizerControl equalizer{playback, settings};
    ASSERT_TRUE(equalizer.load_preset({}));
    player->bind_equalizer(equalizer.handle());
    auto client = connect();

    const auto catalog = call(*client, 1, "equalizer.presets").at("result");
    const auto& presets = catalog.at("presets").as_array();
    ASSERT_GT(presets.size(), 1);
    const auto selected = presets.back().at("id");

    const auto applied = call(*client, 2, "equalizer.apply",
        {
            {"id", selected}
    });
    ASSERT_TRUE(applied.as_object().contains("result"));
    EXPECT_EQ(call(*client, 3, "equalizer.state").at("result").at("matched"), selected);
}

TEST_F(RemoteEndpoint, IndependentClientsReadCompletionsWithoutConsumingEachOthersHistory)
{
    ASSERT_TRUE(load(playback));
    player->synchronize();
    auto first = connect();
    auto second = connect();
    const auto initial = call(*first, 1, "player.completions").at("result");
    ASSERT_FALSE(initial.at("values").as_array().empty());
    EXPECT_EQ(call(*second, 1, "player.completions").at("result"), initial);

    const auto cursor = initial.at("next");
    const auto effect = std::get<app::ControlEffect>(player->open_resources({
        {"test", "next", "Next"}
    }));
    ASSERT_TRUE(effect.operation);
    ASSERT_TRUE(complete_load(playback));
    player->synchronize();

    const auto updated = call(*first, 2, "player.completions",
        {
            {"after",
             cursor}
    }).at("result");
    const auto& values = updated.at("values").as_array();
    ASSERT_EQ(values.size(), 1);
    EXPECT_EQ(std::string{values.front().at("operation").as_string()},
        std::to_string(effect.operation->id));
    EXPECT_EQ(call(
                  *second, 2, "player.completions",
                  {
                      {"after", cursor}
    }
              ).at("result"),
        updated);
    EXPECT_EQ(initial.at("next"), cursor);
}

TEST_F(RemoteEndpoint, SubscriptionIsValidatedAndPublishesOwnedPlaybackState)
{
    ASSERT_TRUE(load(playback));
    auto client = connect();
    EXPECT_EQ(call(*client, 1, "session.subscribe",
                  {
                      {"enabled", "invalid"}
    })
                  .at("error")
                  .at("code"),
        -32602);
    ASSERT_TRUE(call(*client, 2, "session.subscribe",
        {
            {"enabled", true}
    })
            .at("result")
            .at("subscribed")
            .as_bool());

    auto notification = std::async(std::launch::async, [&] {
        while (true) {
            auto value = client->receive();
            if (value.at("params").at("playing").as_bool())
                return value;
        }
    });
    static_cast<void>(player->set_playback(app::PlaybackIntent::playing));
    const auto state = await(notification);
    EXPECT_EQ(state.at("method"), "player.state");
    EXPECT_FALSE(state.as_object().contains("id"));
}

TEST_F(RemoteEndpoint, ExpiredPlayerRetiresOnlyTheOptionalService)
{
    auto client = connect();
    player.reset();
    EXPECT_FALSE(endpoint->poll());
    EXPECT_TRUE(playback.accepting());
}

TEST_F(RemoteEndpoint, NativeEffectMayRetireTheEntireEndpointDuringItsOwnerPoll)
{
    struct Writer final : app::PlaybackSettingsWriter {
        std::function<void()> written;

        void write_volume_position(int) override { written(); }

        void write_boosted(bool) override { }

        void write_equalizer_program(const audio::EqualizerProgram&) override { }

        void write_equalizer_settings(const audio::EqualizerSettings&) override { }
    } writer;

    endpoint.reset();
    player.reset();
    app::VolumeControl owned_volume{playback, writer};
    player = std::make_unique<app::PlayerControl>(playback, owned_volume);
    endpoint = std::make_unique<PlayerEndpoint>(player->handle());
    auto client = connect();
    writer.written = [&] {
        endpoint.reset();
        player.reset();
    };

    EXPECT_THROW(call(*client, 1, "player.volume",
                     {
                         {"position", 37}
    }),
        boost::system::system_error);
    EXPECT_FALSE(endpoint);
    EXPECT_FALSE(player);
    EXPECT_EQ(owned_volume.position(), 37);
    EXPECT_TRUE(playback.accepting());
}

TEST(RemoteEndpointStartup, InvalidCadenceOrOwnerCannotOpenAListener)
{
    EXPECT_THROW(PlayerEndpoint({}), std::invalid_argument);
    app::PlaybackService playback{wiola::testing::passive_output,
        wiola::testing::FakeMediaProvider::unavailable()};
    Settings settings;
    app::VolumeControl volume{playback, settings};
    app::PlayerControl player{playback, volume};
    EndpointOptions options;
    options.state_interval = std::chrono::milliseconds::zero();
    EXPECT_THROW(PlayerEndpoint(player.handle(), options), std::invalid_argument);
}

} // namespace
} // namespace wiola::remote
