/**
 * @file
 * @brief Unit tests for the equalizer control.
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

#include <fakes/decoder.hpp>
#include <fakes/output.hpp>
#include <fakes/provider.hpp>
#include <wiola/app/playback/equalizer_control.hpp>
#include <wiola/media/stream_spec.hpp>
#include <wiola/qt/storage/equalizer_codec.hpp>
#include <wiola/qt/storage/equalizer_preset_file.hpp>
#include <wiola/qt/storage/settings.hpp>
#include <wiola/units.hpp>

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QTemporaryDir>
#include <QVariantList>
#include <QVariantMap>
#include <gtest/gtest.h>

#include <cstddef>
#include <limits>
#include <thread>

namespace {

using namespace wiola::units::literals;
using Control = wiola::app::EqualizerControl;
using wiola::pcm::StreamSpec;

/// A settings file of its own, so a test neither reads nor leaves anything of the user's.
class EqualizerControl : public ::testing::Test {
protected:
    void SetUp() override
    {
        ASSERT_TRUE(directory.isValid());
        settings.clear();
    }

    void restore(Control& control)
    {
        const wiola::app::PlayerSettings restored{
            wiola::platform::qt::QtSettingsAdapter{settings}.read({},
                equalizer.equalizer_config())};
        control.apply_restored(restored);
    }

    QTemporaryDir directory;
    QSettings settings{directory.filePath("settings.ini"), QSettings::IniFormat};
    wiola::platform::qt::QtSettingsAdapter writer{settings};
    wiola::app::PlaybackService equalizer{wiola::testing::passive_output,
        wiola::testing::FakeMediaProvider::unavailable()};
};

TEST_F(EqualizerControl, StartsFlatAndOn)
{
    Control control{equalizer, writer};

    restore(control);

    EXPECT_TRUE(control.enabled());
    EXPECT_FLOAT_EQ(control.preamp(), 0.0F);

    for (std::size_t index = 0; index < control.num_bands(); ++index)
        EXPECT_FLOAT_EQ(control.band_gain(index), 0.0F) << "band " << index;
}

TEST_F(EqualizerControl, GivesBackWhatTheLastRunLeft)
{
    Control{equalizer, writer}.set_band_gain(2, 6.0F);

    wiola::app::PlaybackService next{wiola::testing::passive_output,
        wiola::testing::FakeMediaProvider::unavailable()};

    Control later{next, writer};

    restore(later);

    EXPECT_FLOAT_EQ(later.band_gain(2), 6.0F);
}

TEST_F(EqualizerControl, KeepsWhetherItRuns)
{
    Control control{equalizer, writer};

    control.set_enabled(false);

    wiola::app::PlaybackService next{wiola::testing::passive_output,
        wiola::testing::FakeMediaProvider::unavailable()};

    Control later{next, writer};

    restore(later);

    EXPECT_FALSE(later.enabled());
}

/// What is stored is what was applied: the equalizer decides what it allows, not the file.
TEST_F(EqualizerControl, KeepsWhatTheEqualizerAllowed)
{
    Control control{equalizer, writer};
    const float limit{control.max_band_gain()};

    control.set_band_gain(0, 99.0F);

    EXPECT_FLOAT_EQ(control.band_gain(0), limit);

    wiola::app::PlaybackService next{wiola::testing::passive_output,
        wiola::testing::FakeMediaProvider::unavailable()};

    Control later{next, writer};

    restore(later);

    EXPECT_FLOAT_EQ(later.band_gain(0), limit);
}

/// A band this format cannot carry still has a setting, so it is there for the track that can.
TEST_F(EqualizerControl, KeepsABandTheFormatCannotCarry)
{
    wiola::app::PlaybackService narrow{wiola::testing::passive_output,
        std::make_shared<wiola::testing::FakeMediaProvider>(
            [](const wiola::media::ResourceReference&, const wiola::media::OperationContext&) {
                return wiola::media::DecoderOpenResult{
                    std::make_unique<wiola::testing::FakeDecoder>(wiola::pcm::Frames{64},
                        StreamSpec{.sample_rate = 8_kHz, .num_channels = 2})};
            },
            [](const wiola::media::ResourceReference&, const wiola::media::OperationContext&) {
                return wiola::media::Metadata{};
            }
        )};
    narrow.open({
        wiola::media::ResourceReference{"controlled", "narrow-stream", "Narrow stream"}
    });

    while (narrow.reading())
        std::this_thread::yield();

    static_cast<void>(narrow.pump());
    ASSERT_EQ(narrow.open_result(), wiola::engine::OpenResult::opened);

    Control control{narrow, writer};

    const std::size_t beyond{narrow.num_equalizer_bands()};

    ASSERT_LT(beyond, narrow.equalizer_config().layout.count);

    control.set_band_gain(beyond, 5.0F);

    wiola::app::PlaybackService wide{wiola::testing::passive_output,
        wiola::testing::FakeMediaProvider::unavailable()};

    Control later{wide, writer};

    restore(later);

    ASSERT_GT(wide.num_equalizer_bands(), beyond);
    EXPECT_FLOAT_EQ(later.band_gain(beyond), 5.0F);
}

/// The file is text and can be edited, and a typo leaves the band flat rather than anywhere.
TEST_F(EqualizerControl, IgnoresAStoredValueThatIsNotAGain)
{
    settings.setValue("equalizer/band/1", "high");

    Control control{equalizer, writer};

    restore(control);

    EXPECT_FLOAT_EQ(control.band_gain(1), 0.0F);
}

TEST_F(EqualizerControl, RestoresEveryBandTheLayoutNames)
{
    Control control{equalizer, writer};

    for (std::size_t index = 0; index < equalizer.equalizer_config().layout.count; ++index)
        control.set_band_gain(index, static_cast<float>(index) - 5.0F);

    wiola::app::PlaybackService next{wiola::testing::passive_output,
        wiola::testing::FakeMediaProvider::unavailable()};

    Control later{next, writer};

    restore(later);

    for (std::size_t index = 0; index < equalizer.equalizer_config().layout.count; ++index)
        EXPECT_FLOAT_EQ(later.band_gain(index), static_cast<float>(index) - 5.0F)
            << "band " << index;
}

TEST_F(EqualizerControl, IgnoresANonFiniteStoredGain)
{
    settings.setValue("equalizer/band/1", std::numeric_limits<float>::infinity());

    Control control{equalizer, writer};

    restore(control);

    EXPECT_FLOAT_EQ(control.band_gain(1), 0.0F);
}

} // namespace

TEST_F(EqualizerControl, PersistsWholeParametricProgramsAndStableIdentities)
{
    Control control{equalizer, writer};
    wiola::audio::EqualizerProgram program;
    program.count = 2;
    program.enabled = false;
    program.bands[0] = {.id = {90},
        .kind = wiola::audio::FilterKind::low_shelf,
        .frequency = wiola::units::Frequency{80.0},
        .gain_db = 4.5F,
        .quality = 0.7};
    program.bands[1] = {.id = {12},
        .kind = wiola::audio::FilterKind::notch,
        .frequency = wiola::units::Frequency{2500.0},
        .quality = 5.0,
        .enabled = false};

    ASSERT_TRUE(control.apply_program(program));
    const auto restored = writer.read({}, equalizer.equalizer_config());
    ASSERT_TRUE(restored.equalizer_program);
    EXPECT_EQ(*restored.equalizer_program, program);

    control.apply_restored(restored);
    EXPECT_EQ(control.program(), program);
    EXPECT_FALSE(control.enabled());
    EXPECT_FALSE(control.band_active(1));
    EXPECT_EQ(control.stream_spec(), StreamSpec{});
    EXPECT_DOUBLE_EQ(*control.response_db(wiola::units::Frequency{1000.0}), 0.0);
}

TEST_F(EqualizerControl, InvalidOrFutureProgramDataFallsBackToLegacySettings)
{
    Control control{equalizer, writer};
    settings.setValue("equalizer/band/1", 3.0F);

    for (const QVariant& invalid :
        {QVariant{QVariantMap{{"version", 999}, {"bands", QVariantList{}}, {"enabled", true}}},
            QVariant{QVariantMap{{"version", 1}, {"enabled", true}}},
            QVariant{QVariantMap{{"version", 1}, {"bands", QVariantList{QVariantMap{}}},
                {"enabled", true}}}}) {
        settings.setValue("equalizer/program", invalid);
        const auto restored = writer.read({}, equalizer.equalizer_config());
        EXPECT_FALSE(restored.equalizer_program);
        control.apply_restored(restored);
        EXPECT_FLOAT_EQ(control.band_gain(1), 3.0F);
    }

    const auto before = control.program();
    auto invalid = before;
    invalid.bands[0].quality = -1.0;
    EXPECT_FALSE(control.apply_program(invalid));
    EXPECT_EQ(control.program(), before);
}

TEST_F(EqualizerControl, RejectsProgramsWithTooManyStoredBands)
{
    QVariantList oversized;
    for (std::size_t index = 0; index <= wiola::audio::EqualizerProgram::capacity; ++index)
        oversized.push_back(QVariantMap{});
    settings.setValue("equalizer/program",
        QVariantMap{
            {"version", 1        },
            {"bands",   oversized},
            {"enabled", true     }
    });
    EXPECT_FALSE(writer.read({}, equalizer.equalizer_config()).equalizer_program);
}

TEST_F(EqualizerControl, PersistsAllLayoutProgramsAndExactIdentifiersThroughJson)
{
    using namespace wiola;
    auto profiles = audio::EqualizerSettings::defaults(equalizer.equalizer_config().layout);
    for (std::size_t mode = 0; mode < profiles.programs.size(); ++mode) {
        auto& program = profiles.programs[mode];
        program.bands[0].id = {std::numeric_limits<std::uint64_t>::max()};
        program.bands[0].gain_db = -static_cast<float>(mode + 1);
    }
    auto& surround = profiles.programs[static_cast<std::size_t>(audio::EqualizerMode::surround)];
    surround.independent = true;
    for (std::size_t channel = 0; channel < 6; ++channel)
        surround.bands[surround.count++] = {.id = {1},
            .frequency = wiola::units::Frequency{1000.0},
            .gain_db = -static_cast<float>(channel + 1),
            .channel = channel};

    writer.write_equalizer_settings(profiles);
    settings.sync();
    QSettings reopened{settings.fileName(), QSettings::IniFormat};
    platform::qt::QtSettingsAdapter storage{reopened};
    const auto restored = storage.read({}, equalizer.equalizer_config());
    ASSERT_TRUE(restored.equalizer_settings);
    EXPECT_EQ(*restored.equalizer_settings, profiles);

    const auto bytes =
        QJsonDocument{
            QJsonObject::fromVariantMap(platform::qt::encode_equalizer_settings(profiles))}
            .toJson();
    const auto decoded = platform::qt::decode_equalizer_settings(
        QJsonDocument::fromJson(bytes).object().toVariantMap(), 12.0F
    );
    ASSERT_TRUE(decoded);
    EXPECT_EQ(*decoded, profiles);

    Control control{equalizer, writer};
    control.apply_restored(restored);
    auto migrated = profiles;
    migrated.preserve_volume = true;
    EXPECT_EQ(equalizer.equalizer_settings(), migrated);
}

TEST_F(EqualizerControl, MalformedLayoutAndRouteDataCannotProducePartialSettings)
{
    using namespace wiola;
    const auto profiles = audio::EqualizerSettings::defaults(equalizer.equalizer_config().layout);
    auto root = platform::qt::encode_equalizer_settings(profiles);
    root["version"] = 2;
    EXPECT_FALSE(platform::qt::decode_equalizer_settings(root, 12.0F));

    root = platform::qt::encode_equalizer_settings(profiles);
    auto modes = root.value("programs").toMap();
    modes.remove("stereo");
    root["programs"] = modes;
    EXPECT_FALSE(platform::qt::decode_equalizer_settings(root, 12.0F));

    const auto valid = platform::qt::encode_equalizer_program(profiles.programs[0]);
    for (const QVariant invalid :
        {QVariant{-1}, QVariant{0.5}, QVariant{8}, QVariant{QString{"oops"}}}) {
        auto program = valid;
        auto bands = program.value("bands").toList();
        auto band = bands.front().toMap();
        band["channel"] = invalid;
        bands[0] = band;
        program["bands"] = bands;
        EXPECT_FALSE(platform::qt::decode_equalizer_program(program, 12.0F));
    }
}

TEST_F(EqualizerControl, LegacyParametricValuesStillDecodeWithoutJsonIntegerRounding)
{
    using namespace wiola;
    const auto maximum = std::numeric_limits<std::uint64_t>::max();
    const QVariantMap band{
        {"id",        QVariant::fromValue<qulonglong>(maximum)},
        {"kind",      0                                       },
        {"frequency", 1000.0                                  },
        {"gain",      -3.0F                                   },
        {"quality",   1.0                                     },
        {"enabled",   true                                    }
    };
    const QVariantMap legacy{
        {"version", 1                 },
        {"enabled", true              },
        {"bands",   QVariantList{band}}
    };

    const auto decoded = platform::qt::decode_equalizer_program(legacy, 12.0F);

    ASSERT_TRUE(decoded);
    EXPECT_EQ(decoded->bands[0].id.value, maximum);
    EXPECT_FALSE(decoded->independent);
    EXPECT_FALSE(decoded->bands[0].channel);
}

TEST_F(EqualizerControl, RestoresBothComparisonSlotsAndTheirModeSpecificSelection)
{
    Control control{equalizer, writer};
    control.set_band_gain(0, 3.0F);
    ASSERT_TRUE(control.select_comparison(1));
    ASSERT_TRUE(control.set_independent(true));
    control.select_channel(1);
    control.set_band_gain(0, -4.0F);
    const auto expected = control.workspace();
    settings.sync();
    Control restored{equalizer, writer};
    restore(restored);
    EXPECT_EQ(restored.workspace(), expected);
    EXPECT_EQ(restored.comparison_slot(), 1U);
    EXPECT_TRUE(restored.independent());
    restored.select_channel(1);
    EXPECT_FLOAT_EQ(restored.band_gain(0), -4);
    ASSERT_TRUE(restored.select_comparison(0));
    EXPECT_FLOAT_EQ(restored.band_gain(0), 3);
}

TEST(EqualizerWorkspaceCodec, JsonRoundTripIsAtomicForBothSlotsInEveryMode)
{
    auto workspace = wiola::app::EqualizerWorkspace::from_settings(
        wiola::audio::EqualizerSettings::defaults({})
    );
    auto changed =
        std::make_shared<wiola::audio::EqualizerProgram>(*workspace.modes[2].versions[1]);
    changed->bands[0].id.value = std::numeric_limits<std::uint64_t>::max();
    changed->bands[0].gain_db = 3;
    workspace.modes[2].versions[1] = changed;
    workspace.modes[2].active = 1;
    const auto encoded = wiola::platform::qt::encode_equalizer_workspace(workspace);
    const auto json = QJsonDocument::fromVariant(encoded).toJson();
    const auto decoded =
        wiola::platform::qt::decode_equalizer_workspace(QJsonDocument::fromJson(json).toVariant(),
            12);
    ASSERT_TRUE(decoded);
    EXPECT_EQ(*decoded, workspace);

    auto bad = encoded;
    auto modes = bad.value("modes").toMap();
    auto stereo = modes.value("stereo").toMap();
    stereo["active"] = 0.5;
    modes["stereo"] = stereo;
    bad["modes"] = modes;
    EXPECT_FALSE(wiola::platform::qt::decode_equalizer_workspace(bad, 12));
    bad = encoded;
    bad["version"] = 2;
    EXPECT_FALSE(wiola::platform::qt::decode_equalizer_workspace(bad, 12));
    modes.remove("surround");
    bad["version"] = 1;
    bad["modes"] = modes;
    EXPECT_FALSE(wiola::platform::qt::decode_equalizer_workspace(bad, 12));
}

TEST_F(EqualizerControl, NamedPresetsSurviveResetAndReopenWithUtf8Names)
{
    wiola::app::EqualizerPresets library{writer, 12};
    Control control{equalizer, writer, &library};
    ASSERT_EQ(control.presets(), &library);
    control.set_band_gain(0, 3);
    const auto value = std::make_shared<const wiola::audio::EqualizerProgram>(
        control.workspace().modes[1].program()
    );
    ASSERT_TRUE(library.save({.name = "Мой звук", .program = value}));
    ASSERT_TRUE(control.reset());
    settings.sync();
    QSettings reopened{settings.fileName(), QSettings::IniFormat};
    wiola::platform::qt::QtSettingsAdapter adapter{reopened};
    wiola::app::EqualizerPresets restored{adapter, 12};
    ASSERT_EQ(restored.values().size(), 1U);
    EXPECT_EQ(restored.values()[0].name, "Мой звук");
    EXPECT_EQ(*restored.values()[0].program, *value);
    EXPECT_TRUE(control.load_preset(*restored.values()[0].program));
    EXPECT_FLOAT_EQ(control.band_gain(0), 3);
}

TEST(EqualizerPresetCodec, ValidatesPortableFilesAndPreservesExactBandIdentifiers)
{
    using namespace wiola;
    auto program = std::make_shared<audio::EqualizerProgram>(audio::EqualizerProgram::graphic({}));
    program->bands[0].id.value = std::numeric_limits<std::uint64_t>::max();
    app::EqualizerPreset preset{.name = "Test",
        .mode = audio::EqualizerMode::surround,
        .program = program};
    const auto encoded = platform::qt::encode_equalizer_preset(preset);
    const auto json = QJsonDocument::fromVariant(encoded).toJson();
    const auto restored =
        platform::qt::decode_equalizer_preset(QJsonDocument::fromJson(json).toVariant(), 12);
    ASSERT_TRUE(restored);
    EXPECT_EQ(*restored->program, *program);
    EXPECT_EQ(restored->mode, preset.mode);
    auto bad = encoded;
    for (const auto& key : {"version", "format", "mode", "program", "name"}) {
        bad = encoded;
        bad.remove(key);
        EXPECT_FALSE(platform::qt::decode_equalizer_preset(bad, 12)) << key;
    }
    bad = encoded;
    bad["name"] = "";
    EXPECT_FALSE(platform::qt::decode_equalizer_preset(bad, 12));
    preset.mode.reset();
    EXPECT_TRUE(platform::qt::decode_equalizer_preset(platform::qt::encode_equalizer_preset(preset),
        12));
}

TEST_F(EqualizerControl, CorruptPresetCollectionsNeverRestoreAPartialLibrary)
{
    const auto valid = wiola::platform::qt::encode_equalizer_preset({.name = "Valid",
        .program = std::make_shared<const wiola::audio::EqualizerProgram>()});
    settings.setValue("equalizer/presets", QVariantList{valid, QVariantMap{}});
    EXPECT_TRUE(writer.read_presets(12).empty());
    QVariantList too_many;
    for (std::size_t index = 0; index <= wiola::app::EqualizerPresets::capacity; ++index)
        too_many.push_back(valid);
    settings.setValue("equalizer/presets", too_many);
    EXPECT_TRUE(writer.read_presets(12).empty());
}

TEST(EqualizerPresetFile, RoundTripsPortableFilesAndRejectsUnreadableInvalidOrOversizedInput)
{
    using namespace wiola;
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const auto path = directory.filePath("Мой звук.wiola-eq.json");
    auto program = std::make_shared<audio::EqualizerProgram>(audio::EqualizerProgram::graphic({}));
    program->bands[0].gain_db = 3;
    const app::EqualizerPreset preset{.name = "Мой звук", .program = program};
    using File = platform::qt::EqualizerPresetFile;
    EXPECT_TRUE(File::write(path, preset, 12));
    const auto read = File::read(path, 12);
    ASSERT_TRUE(read);
    EXPECT_EQ(read->name, preset.name);
    EXPECT_EQ(*read->program, *preset.program);
    EXPECT_FALSE(File::read(directory.filePath("missing"), 12));
    EXPECT_FALSE(File::write(directory.path(), preset, 12));
    auto invalid = preset;
    invalid.name.clear();
    EXPECT_FALSE(File::write(path, invalid, 12));
    EXPECT_TRUE(File::read(path, 12));
    QFile data{path};
    ASSERT_TRUE(data.open(QIODevice::WriteOnly | QIODevice::Truncate));
    ASSERT_GT(data.write("not json"), 0);
    data.close();
    EXPECT_FALSE(File::read(path, 12));
    ASSERT_TRUE(data.open(QIODevice::WriteOnly | QIODevice::Truncate));
    ASSERT_TRUE(data.resize(File::maximum_bytes + 1));
    data.close();
    EXPECT_FALSE(File::read(path, 12));
}

TEST(EqualizerPresetStore, FailedSavingRestoresTheCachedLibraryBeforeAnyLaterRetry)
{
    using namespace wiola;
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    // A directory cannot be replaced by an INI file on any supported platform.
    QSettings blocked{directory.path(), QSettings::IniFormat};
    platform::qt::QtSettingsAdapter adapter{blocked};
    const app::EqualizerPreset original{.name = "Original",
        .program = std::make_shared<const audio::EqualizerProgram>()};
    EXPECT_FALSE(adapter.write_presets({original}));
    EXPECT_TRUE(adapter.read_presets(12).empty());
    EXPECT_FALSE(blocked.contains("equalizer/presets"));

    blocked.setValue("equalizer/presets",
        QVariantList{platform::qt::encode_equalizer_preset(original)});
    EXPECT_FALSE(adapter.write_presets({}));
    const auto restored = adapter.read_presets(12);
    ASSERT_EQ(restored.size(), 1U);
    EXPECT_EQ(restored[0].name, "Original");
}

TEST_F(EqualizerControl, ToneControlsAndListeningOptionsRoundTripWithoutChangingManualBands)
{
    using namespace wiola;
    Control control{equalizer, writer};
    auto route = control.program();
    const auto manual = route.bands;
    route.tones = {.bass = 3, .warmth = -2, .brightness = 1};
    ASSERT_TRUE(control.apply_program(route));
    ASSERT_TRUE(control.set_independent(true));
    control.select_channel(1);
    EXPECT_EQ(control.program().tones, route.tones);
    EXPECT_EQ(control.program().bands[0], manual[0]);
    ASSERT_TRUE(control.set_options(false, false));

    const auto decoded = platform::qt::decode_equalizer_workspace(
        platform::qt::encode_equalizer_workspace(control.workspace()), 12
    );
    ASSERT_TRUE(decoded);
    EXPECT_EQ(*decoded, control.workspace());
    EXPECT_FALSE(decoded->preserve_volume);
    EXPECT_FALSE(decoded->match_loudness);
    EXPECT_EQ(decoded->modes[static_cast<std::size_t>(control.mode())].program().tones,
        route.tones);

    auto stored = platform::qt::encode_equalizer_program(route);
    stored["version"] = 2;
    stored.remove("tones");
    const auto legacy = platform::qt::decode_equalizer_program(stored, 12);
    ASSERT_TRUE(legacy);
    EXPECT_EQ(legacy->tones, audio::ToneSettings{});
    EXPECT_EQ(legacy->bands, manual);

    stored["version"] = 3;
    EXPECT_FALSE(platform::qt::decode_equalizer_program(stored, 12));
    stored = platform::qt::encode_equalizer_program(route);
    stored["tones"] = QVariantMap{
        {"bass",       7},
        {"warmth",     0},
        {"brightness", 0}
    };
    EXPECT_FALSE(platform::qt::decode_equalizer_program(stored, 12));
}

TEST(EqualizerWorkspaceCodec, MalformedToneOptionsAndVersionsAreRejectedAtomically)
{
    using namespace wiola;
    const auto settings = audio::EqualizerSettings::defaults({});
    const auto valid = platform::qt::encode_equalizer_program(settings.programs[0]);
    auto invalid = valid;
    auto tones = invalid["tones"].toMap();
    tones["warmth"] = "not-a-number";
    invalid["tones"] = tones;
    EXPECT_FALSE(platform::qt::decode_equalizer_program(invalid, 12));
    invalid = valid;
    auto bands = invalid["bands"].toList();
    auto first = bands.front().toMap();
    first["enabled"] = "yes";
    bands[0] = first;
    invalid["bands"] = bands;
    EXPECT_FALSE(platform::qt::decode_equalizer_program(invalid, 12));

    auto profiles = platform::qt::encode_equalizer_settings(settings);
    profiles["preserveVolume"] = "yes";
    EXPECT_FALSE(platform::qt::decode_equalizer_settings(profiles, 12));
    const auto workspace = app::EqualizerWorkspace::from_settings(settings);
    auto stored = platform::qt::encode_equalizer_workspace(workspace);
    stored["matchLoudness"] = 1;
    EXPECT_FALSE(platform::qt::decode_equalizer_workspace(stored, 12));
    stored = platform::qt::encode_equalizer_workspace(workspace);
    auto modes = stored["modes"].toMap();
    auto stereo = modes["stereo"].toMap();
    stereo["b"] = invalid;
    modes["stereo"] = stereo;
    stored["modes"] = modes;
    EXPECT_FALSE(platform::qt::decode_equalizer_workspace(stored, 12));
}

TEST(EqualizerPresetIdentity, OptionalIdentityPreservesLegacyEnvelopeAndReadsVersionTwo)
{
    using namespace wiola;
    app::EqualizerPreset preset{.name = "Saved",
        .program = std::make_shared<const audio::EqualizerProgram>(),
        .id = {"saved:0123456789abcdef0123456789abcdef"}};

    auto encoded = platform::qt::encode_equalizer_preset(preset);
    EXPECT_EQ(encoded.value("version").toInt(), 1);
    const auto restored = platform::qt::decode_equalizer_preset(encoded, 12);
    ASSERT_TRUE(restored);
    EXPECT_EQ(restored->id, preset.id);

    auto version_two = encoded;
    version_two["version"] = 2;
    ASSERT_TRUE(platform::qt::decode_equalizer_preset(version_two, 12));
    EXPECT_EQ(platform::qt::decode_equalizer_preset(version_two, 12)->id, preset.id);
    version_two.remove("id");
    EXPECT_FALSE(platform::qt::decode_equalizer_preset(version_two, 12));

    auto legacy = encoded;
    legacy.remove("id");
    const auto legacy_sound = platform::qt::decode_equalizer_preset(legacy, 12);
    ASSERT_TRUE(legacy_sound);
    EXPECT_TRUE(legacy_sound->id.value.empty());
    EXPECT_EQ(*legacy_sound->program, *preset.program);

    auto malformed = encoded;
    malformed["id"] = 12;
    EXPECT_FALSE(platform::qt::decode_equalizer_preset(malformed, 12));

    malformed["id"] = QStringLiteral("saved:0123456789abcdef0123456789abcdeg");
    EXPECT_FALSE(platform::qt::decode_equalizer_preset(malformed, 12));

    encoded["id"] = "builtin:flat";
    EXPECT_FALSE(platform::qt::decode_equalizer_preset(encoded, 12));
}
