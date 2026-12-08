#include "dispatcher.hpp"

#include <app/control/tests/support.hpp>
#include <wiola/app/playback/equalizer_control.hpp>

#include <limits>

namespace wiola::remote {
namespace {

class RemoteDispatch : public app::test::PlayerControlTest {
protected:
    app::PlayerControl player{playback, volume};

    boost::json::value call(std::string method, std::string_view parameters)
    {
        return call(std::move(method), boost::json::parse(parameters).as_object());
    }

    boost::json::value call(std::string method, boost::json::object parameters = {})
    {
        return boost::json::parse(dispatch(player.handle(),
            {1, std::move(method), std::move(parameters)}));
    }
};

TEST_F(RemoteDispatch, StateAndExplicitTransportUseTheNativeOwner)
{
    EXPECT_EQ(call("player.state").at("result").at("state"), "idle");
    ASSERT_TRUE(app::test::load(playback));

    for (const auto& [method, intent] : {
             std::pair{"player.play",  app::PlaybackIntent::playing},
             std::pair{"player.pause", app::PlaybackIntent::paused },
             std::pair{"player.stop",  app::PlaybackIntent::stopped}
    }) {
        const auto result = call(method);
        ASSERT_TRUE(result.as_object().contains("result"));
        EXPECT_EQ(playback.playing(), intent == app::PlaybackIntent::playing);
    }
    const auto state = call("player.state").at("result");
    EXPECT_EQ(std::string{state.at("installed").at("occurrence").as_string()},
        std::to_string(player.state().playback.identity->occurrence.value));
    EXPECT_TRUE(state.at("duration").is_double());
}

TEST_F(RemoteDispatch, OptionsAndVolumeRetainIdempotenceAndDurability)
{
    const auto saved = call("player.volume", R"({"position":40})");
    EXPECT_EQ(saved.at("result").at("durability"), "saved");
    EXPECT_EQ(player.state().volume_position, 40);

    settings.fail = true;
    const auto failed = call("player.volume", R"({"position":50})");
    EXPECT_EQ(failed.at("result").at("durability"), "failed");
    EXPECT_EQ(player.state().volume_position, 50);

    for (const auto mode : {"none", "track", "all"}) {
        const boost::json::object parameters{
            {"mode", mode}
        };
        ASSERT_TRUE(call("player.repeat", parameters).as_object().contains("result"));
        EXPECT_EQ(call("player.state").at("result").at("repeat"), mode);
    }

    const auto off = call("player.shuffle", R"({"enabled":false})");
    const auto on = call("player.shuffle", R"({"enabled":true})");
    const auto again = call("player.shuffle", R"({"enabled":true})");
    EXPECT_FALSE(off.at("result").at("changed").as_bool());
    EXPECT_TRUE(on.at("result").at("changed").as_bool());
    EXPECT_FALSE(again.at("result").at("changed").as_bool());
}

TEST_F(RemoteDispatch, InvalidParametersRejectBeforeNativeMutation)
{
    const auto before = player.state().volume_position;
    for (const auto parameters : {"{}", R"({"position":true})", R"({"position":1.5})",
             R"({"position":2147483648})", R"({"position":10,"unknown":false})"}) {
        EXPECT_EQ(call("player.volume", parameters).at("error").at("code"), -32602);
    }
    EXPECT_EQ(player.state().volume_position, before);

    const auto repeat = call("player.repeat", R"({"mode":"bad"})");
    const auto shuffle = call("player.shuffle", R"({"enabled":"true"})");
    const auto play = call("player.play", R"({"unexpected":1})");
    EXPECT_EQ(repeat.at("error").at("code"), -32602);
    EXPECT_EQ(shuffle.at("error").at("code"), -32602);
    EXPECT_EQ(play.at("error").at("code"), -32602);
    EXPECT_EQ(call("unknown").at("error").at("code"), -32601);
}

TEST_F(RemoteDispatch, SeekPreservesInstalledIdentityAndRejectsLateOrMalformedTargets)
{
    ASSERT_TRUE(app::test::load(playback));
    const auto identity = *player.state().playback.identity;
    boost::json::object parameters{
        {"occurrence", std::to_string(identity.occurrence.value)        },
        {"generation", std::to_string(identity.generation)              },
        {"seconds",    player.state().playback.total_time->seconds() / 2},
        {"relative",   false                                            }
    };
    EXPECT_TRUE(call("player.seek", parameters).as_object().contains("result"));

    parameters["generation"] = "0";
    EXPECT_EQ(call("player.seek", parameters).at("error").at("code"), -32602);
    parameters["generation"] = std::to_string(identity.generation + 1);
    EXPECT_EQ(call("player.seek", parameters).at("error").at("message"), "stale_target");
    parameters["generation"] = std::to_string(identity.generation);
    parameters["relative"] = true;
    parameters["seconds"] = -1;
    EXPECT_TRUE(call("player.seek", parameters).as_object().contains("result"));
}

TEST_F(RemoteDispatch, NavigationReturnsTheOriginalLoadReceipt)
{
    const auto opened = player.open_resources({
        media::ResourceReference{"test", "first",  "First" },
        media::ResourceReference{"test", "second", "Second"}
    });
    ASSERT_TRUE(std::holds_alternative<app::ControlEffect>(opened));
    ASSERT_TRUE(app::test::complete_load(playback));

    const auto next = call("player.next");
    ASSERT_TRUE(next.as_object().contains("result"));
    EXPECT_TRUE(next.at("result").as_object().contains("operation"));
    ASSERT_TRUE(app::test::complete_load(playback));
    EXPECT_TRUE(call("player.previous").at("result").as_object().contains("operation"));
}

TEST_F(RemoteDispatch, NonNumericAndNonFiniteSeekValuesCannotReachPlayback)
{
    boost::json::object parameters{
        {"occurrence", "1"  },
        {"generation", "1"  },
        {"seconds",    "bad"},
        {"relative",   false}
    };
    EXPECT_EQ(call("player.seek", parameters).at("error").at("code"), -32602);

    parameters["seconds"] = std::numeric_limits<double>::quiet_NaN();
    EXPECT_EQ(call("player.seek", parameters).at("error").at("code"), -32602);
}

TEST_F(RemoteDispatch, NativeErrorsAndRetiredCapabilitiesStayExplicit)
{
    EXPECT_EQ(call("player.play").at("error").at("message"), "unavailable");
    EXPECT_EQ(call("player.next").at("error").at("message"), "unavailable");
    EXPECT_EQ(call("player.previous").at("error").at("message"), "unavailable");

    const auto absent = call("equalizer.enabled", R"({"enabled":false})");
    EXPECT_EQ(absent.at("error").at("message"), "unavailable");

    app::EqualizerControl equalizer{playback, settings};
    player.bind_equalizer(equalizer.handle());
    const auto bypass = call("equalizer.enabled", R"({"enabled":false})");
    const auto preset = call("equalizer.apply", R"({"id":"builtin:rock"})");
    const auto invalid = call("equalizer.apply", R"({"id":""})");
    EXPECT_TRUE(bypass.as_object().contains("result"));
    EXPECT_TRUE(preset.as_object().contains("result"));
    EXPECT_EQ(invalid.at("error").at("code"), -32602);

    auto other = std::make_unique<app::PlayerControl>(playback, volume);
    const auto handle = other->handle();
    other.reset();
    const auto retired = boost::json::parse(dispatch(handle, {1, "player.state"}));
    EXPECT_EQ(retired.at("error").at("code"), -32001);

    playback.stop_accepting();
    EXPECT_EQ(call("player.pause").at("error").at("message"), "shutting_down");
}

} // namespace
} // namespace wiola::remote
