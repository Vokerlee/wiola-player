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

#include "dispatch_support.hpp"
#include "preset_values.hpp"
#include "reply.hpp"

#include <array>
#include <limits>

namespace wiola::remote {
namespace {

using test::RemoteDispatch;

struct PresetStore final : app::EqualizerPresetStore {
    std::vector<app::EqualizerPreset> values;

    std::vector<app::EqualizerPreset> read_presets(float) const override { return values; }

    bool write_presets(const std::vector<app::EqualizerPreset>& proposed) override
    {
        values = proposed;
        return true;
    }
};

TEST_F(RemoteDispatch, PresetQueriesKeepUnavailableAndRetiredBindingsExplicit)
{
    for (const auto method : {"equalizer.presets", "equalizer.state"}) {
        EXPECT_EQ(call(method).at("error").at("message"), "unavailable");
        EXPECT_EQ(call(method, R"({"unknown":true})").at("error").at("code"), -32602);
    }

    auto equalizer = std::make_unique<app::EqualizerControl>(playback, settings);
    player.bind_equalizer(equalizer->handle());
    EXPECT_TRUE(call("equalizer.presets").as_object().contains("result"));
    equalizer.reset();

    EXPECT_EQ(call("equalizer.state").at("error").at("message"), "unavailable");

    playback.stop_accepting();
    EXPECT_EQ(call("equalizer.presets").at("error").at("message"), "shutting_down");
}

TEST_F(RemoteDispatch, DiscoveredBuiltinIdsSelectTheExistingNativePresetWorkflow)
{
    app::EqualizerControl equalizer{playback, settings};
    ASSERT_TRUE(equalizer.load_preset({}));
    player.bind_equalizer(equalizer.handle());

    const auto catalog = call("equalizer.presets").at("result");
    const auto& presets = catalog.at("presets").as_array();
    ASSERT_EQ(presets.size(), app::builtin_equalizer_presets().size());
    EXPECT_EQ(catalog.at("state").at("matched"), "builtin:flat");
    EXPECT_EQ(presets.front().at("origin"), "builtin");
    EXPECT_TRUE(presets.front().at("genre").is_null());

    for (const auto& preset : presets) {
        const auto applied = call("equalizer.apply",
            boost::json::object{
                {"id", preset.at("id")}
        });
        ASSERT_TRUE(applied.as_object().contains("result"));
        EXPECT_EQ(call("equalizer.state").at("result").at("matched"), preset.at("id"));
        EXPECT_TRUE(preset.at("compatible").as_bool());

        if (preset.at("id") == "builtin:hip-hop")
            EXPECT_EQ(preset.at("genre"), "hip_hop");
    }

    ASSERT_TRUE(call("equalizer.enabled", R"({"enabled":false})").as_object().contains("result"));
    EXPECT_FALSE(call("equalizer.state").at("result").at("enabled").as_bool());
    EXPECT_EQ(catalog.at("state").at("matched"), "builtin:flat");
}

TEST_F(RemoteDispatch, SavedPresetIdentitySurvivesRenameAndReordering)
{
    PresetStore store;
    app::EqualizerPresets library{store, 12};
    const auto program = app::genre_equalizer_presets().front().apply_to({});
    ASSERT_TRUE(library.save({.name = "Первый",
        .program = std::make_shared<const audio::EqualizerProgram>(program)}));
    ASSERT_TRUE(library.save({.name = "Second",
        .program = std::make_shared<const audio::EqualizerProgram>()}));
    const auto first = library.values().front().id;

    app::EqualizerControl equalizer{playback, settings, &library};
    player.bind_equalizer(equalizer.handle());
    const auto original = call("equalizer.presets").at("result");

    ASSERT_TRUE(library.rename(first, "Renamed"));
    ASSERT_TRUE(library.move(first, 1));
    const auto changed = call("equalizer.presets").at("result");
    const auto& last = changed.at("presets").as_array().back();

    EXPECT_EQ(std::string{last.at("id").as_string()}, first.value);
    EXPECT_EQ(last.at("name"), "Renamed");
    EXPECT_EQ(last.at("origin"), "saved");
    EXPECT_TRUE(last.at("genre").is_null());
    EXPECT_EQ(original.at("presets").as_array()[app::builtin_equalizer_presets().size()].at("name"),
        "Первый");

    ASSERT_TRUE(call("equalizer.apply",
        boost::json::object{
            {"id", first.value}
    })
            .as_object()
            .contains("result"));
    EXPECT_EQ(std::string{call("equalizer.state").at("result").at("matched").as_string()},
        first.value);
}

TEST_F(RemoteDispatch, FullPresetCatalogRemainsWithinTheReplyByteLimit)
{
    PresetStore store;
    app::EqualizerPresets library{store, 12};
    const auto program = std::make_shared<const audio::EqualizerProgram>();

    for (std::size_t index = 0; index < app::EqualizerPresets::capacity; ++index) {
        const auto suffix = std::to_string(index);
        const auto name = std::string(240 - suffix.size(), '"') + suffix;
        ASSERT_TRUE(library.save({.name = name, .program = program}));
    }

    app::EqualizerControl equalizer{playback, settings, &library};
    player.bind_equalizer(equalizer.handle());
    const auto response = call("equalizer.presets");
    ASSERT_TRUE(response.as_object().contains("result"));
    EXPECT_EQ(response.at("result").at("presets").as_array().size(),
        app::builtin_equalizer_presets().size() + app::EqualizerPresets::capacity);

    const auto bytes = boost::json::serialize(response);
    EXPECT_LE(bytes.size(), maximum_response_bytes);
    EXPECT_TRUE(std::holds_alternative<ReplyResult>(decode_reply(bytes)));
}

TEST(PresetWireValues, KeepsAllModesWideRevisionsAndCustomSoundExplicit)
{
    constexpr std::array modes{
        std::pair{audio::EqualizerMode::mono,     "mono"    },
        std::pair{audio::EqualizerMode::stereo,   "stereo"  },
        std::pair{audio::EqualizerMode::surround, "surround"},
        std::pair{audio::EqualizerMode::other,    "other"   }
    };

    for (const auto& [mode, name] : modes) {
        app::PresetState state;
        state.mode = mode;
        state.library_revision = std::numeric_limits<std::uint64_t>::max();
        state.identities_persisted = false;
        const auto value = preset_value(state);

        EXPECT_EQ(value.at("mode"), name);
        EXPECT_TRUE(value.at("matched").is_null());
        EXPECT_EQ(value.at("library_revision"), "18446744073709551615");
        EXPECT_FALSE(value.at("identities_persisted").as_bool());
    }
}

TEST(PresetWireValues, PreservesSavedPresetCompatibilityWithoutExportingDspPrograms)
{
    app::PresetCatalog supplied;
    supplied.presets.push_back({app::EqualizerPresetId{"saved:example"}, app::PresetOrigin::saved,
        "My sound", {}, false});
    const auto catalog = preset_value(supplied);
    const auto& preset = catalog.at("presets").as_array().front();

    EXPECT_FALSE(preset.at("compatible").as_bool());
    EXPECT_EQ(preset.at("name"), "My sound");
    EXPECT_EQ(preset.at("id"), "saved:example");
    EXPECT_FALSE(preset.as_object().contains("program"));
}

} // namespace
} // namespace wiola::remote
