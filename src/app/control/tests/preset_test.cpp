#include "support.hpp"

#include <wiola/app/playback/equalizer_control.hpp>

#include <algorithm>
#include <atomic>
#include <functional>
#include <utility>

namespace wiola::app::test {
namespace {

struct HookedSettings final : PlaybackSettingsWriter {
    std::function<void()> callback;
    bool durable{true};

    bool writes_are_durable() const noexcept override { return durable; }

    void write()
    {
        const auto once = std::exchange(callback, {});
        if (once)
            once();
    }

    void write_volume_position(int) override { write(); }

    void write_boosted(bool) override { write(); }

    void write_equalizer_program(const audio::EqualizerProgram&) override { write(); }

    void write_equalizer_settings(const audio::EqualizerSettings&) override { write(); }
};

struct PresetStore final : EqualizerPresetStore {
    std::vector<EqualizerPreset> values;
    bool fail{};

    std::vector<EqualizerPreset> read_presets(float) const override { return values; }

    bool write_presets(const std::vector<EqualizerPreset>& proposed) override
    {
        if (fail)
            return false;
        values = proposed;
        return true;
    }
};

} // namespace

TEST_F(PlayerControlTest, PresetCatalogIsOwnedAndWorksWithoutAnEditorWindow)
{
    PresetStore store;
    EqualizerPresets library{store, 12};
    ASSERT_TRUE(library.save({.name = "Flat",
        .program = std::make_shared<const audio::EqualizerProgram>()}));
    PlayerControl control{playback, volume};
    EXPECT_EQ(std::get<ControlError>(control.preset_catalog()), ControlError::unavailable);
    auto editor = std::make_unique<EqualizerControl>(playback, settings, &library);
    ASSERT_TRUE(editor->load_preset({}));
    control.bind_equalizer(editor->handle());

    const auto catalog = std::get<PresetCatalog>(control.preset_catalog());
    ASSERT_EQ(catalog.presets.size(), 14);
    EXPECT_EQ(catalog.state.matched, library.values()[0].id);
    EXPECT_NE(catalog.presets[0].id, catalog.presets.back().id);
    ASSERT_TRUE(library.rename("Flat", "Renamed"));
    EXPECT_EQ(catalog.presets.back().name, "Flat");
    EXPECT_EQ(std::get<PresetCatalog>(control.preset_catalog()).presets.back().name, "Renamed");

    editor.reset();
    EXPECT_EQ(std::get<ControlError>(control.preset_catalog()), ControlError::unavailable);
    playback.stop_accepting();
    EXPECT_EQ(std::get<ControlError>(control.preset_catalog()), ControlError::shutting_down);
}

TEST_F(PlayerControlTest, PresetObservationsDistinguishFlatGenresCustomAndModeCompatibility)
{
    EqualizerControl editor{playback, settings};
    PlayerControl control{playback, volume};
    control.bind_equalizer(editor.handle());
    ASSERT_TRUE(editor.load_preset({}));
    EXPECT_EQ(std::get<PresetCatalog>(control.preset_catalog()).state.matched,
        EqualizerPresetId{"builtin:flat"});

    for (const auto& curve : genre_equalizer_presets()) {
        ASSERT_TRUE(editor.apply_program(curve.apply_to(editor.program())));
        const auto catalog = std::get<PresetCatalog>(control.preset_catalog());
        const auto builtin = std::ranges::find(builtin_equalizer_presets(),
            std::optional{curve.genre}, &BuiltinEqualizerPreset::genre);
        EXPECT_EQ(catalog.state.matched, builtin->id);
    }
    auto edited = editor.program();
    edited.bands[0].gain_db += .1F;
    ASSERT_TRUE(editor.apply_program(edited));
    EXPECT_FALSE(std::get<PresetCatalog>(control.preset_catalog()).state.matched);

    PresetStore store;
    EqualizerPresets library{store, 12};
    auto surround = std::make_shared<audio::EqualizerProgram>();
    surround->independent = true;
    ASSERT_TRUE(library.save(
        {.name = "Surround", .mode = audio::EqualizerMode::surround, .program = surround}
    ));
    EqualizerControl with_library{playback, settings, &library};
    control.bind_equalizer(with_library.handle());
    const auto catalog = std::get<PresetCatalog>(control.preset_catalog());
    EXPECT_FALSE(catalog.presets.back().compatible);
}

TEST_F(PlayerControlTest, WholeOutputPresetCommitsAllRoutesAsOneUndoEdit)
{
    ASSERT_TRUE(load(playback));
    EqualizerControl editor{playback, settings};
    ASSERT_TRUE(editor.set_independent(true));
    const auto before = editor.workspace();
    PlayerControl control{playback, volume};
    control.bind_equalizer(editor.handle());
    const auto writes = settings.writes;

    const auto applied = std::get<ControlEffect>(control.apply_preset({"builtin:rock"}));
    EXPECT_TRUE(applied.changed);
    EXPECT_EQ(settings.writes, writes + 1);
    EXPECT_TRUE(editor.independent());
    const auto& program =
        editor.workspace().modes[static_cast<std::size_t>(editor.mode())].program();
    EXPECT_EQ(program.count, 15 * (editor.stream_spec().num_channels + 1));
    ASSERT_TRUE(editor.undo());
    EXPECT_EQ(editor.workspace(), before);
}

TEST_F(PlayerControlTest, EditorScopeIsCapturedAndPresetSelectionPreservesBypassAndOtherSettings)
{
    ASSERT_TRUE(load(playback));
    EqualizerControl editor{playback, settings};
    editor.set_enabled(false);
    auto route = editor.program();
    route.tones.bass = 2;
    ASSERT_TRUE(editor.apply_program(route));
    PlayerControl control{playback, volume};
    control.bind_equalizer(editor.handle());
    auto scope = preset_editor_scope(editor);
    EXPECT_TRUE(std::get<ControlEffect>(control.apply_preset({"builtin:jazz"}, scope)).changed);
    EXPECT_FALSE(editor.enabled());
    EXPECT_EQ(editor.program().tones.bass, 2);
    ASSERT_TRUE(editor.select_comparison(1));
    EXPECT_EQ(std::get<ControlError>(control.apply_preset({"builtin:flat"}, scope)),
        ControlError::stale_target);
    scope.mode = audio::EqualizerMode::count;
    EXPECT_EQ(std::get<ControlError>(control.apply_preset({"builtin:flat"}, scope)),
        ControlError::invalid_argument);
}

TEST_F(PlayerControlTest, PresetAdmissionRejectsMissingInvalidAndRetiredContexts)
{
    PlayerControl control{playback, volume};
    EXPECT_EQ(std::get<ControlError>(control.apply_preset({"builtin:flat"})),
        ControlError::unavailable);
    EqualizerControl editor{playback, settings};
    control.bind_equalizer(editor.handle());
    EXPECT_EQ(std::get<ControlError>(control.apply_preset({"absent"})), ControlError::not_found);
    auto scope = preset_editor_scope(editor);
    scope.comparison = 2;
    EXPECT_EQ(std::get<ControlError>(control.apply_preset({"builtin:flat"}, scope)),
        ControlError::invalid_argument);
    scope = preset_editor_scope(editor);
    scope.mode = editor.mode() == audio::EqualizerMode::mono ? audio::EqualizerMode::stereo
                                                             : audio::EqualizerMode::mono;
    EXPECT_EQ(std::get<ControlError>(control.apply_preset({"builtin:flat"}, scope)),
        ControlError::incompatible_mode);
    scope = preset_editor_scope(editor);
    scope.target = EqualizerRoute{audio::EqualizerProgram::max_channels};
    EXPECT_EQ(std::get<ControlError>(control.apply_preset({"builtin:flat"}, scope)),
        ControlError::invalid_argument);
    scope.target = EqualizerRoute{0};
    EXPECT_EQ(std::get<ControlError>(control.apply_preset({"builtin:flat"}, scope)),
        ControlError::stale_target);
    playback.stop_accepting();
    EXPECT_EQ(std::get<ControlError>(control.apply_preset({"builtin:flat"})),
        ControlError::shutting_down);
}

TEST_F(PlayerControlTest, ScopedPresetLeavesOtherRoutesIntactAndFlatIsIdempotent)
{
    ASSERT_TRUE(load(playback));
    EqualizerControl editor{playback, settings};
    PlayerControl control{playback, volume};
    control.bind_equalizer(editor.handle());
    ASSERT_TRUE(std::get<ControlEffect>(control.apply_preset({"builtin:flat"})).changed);
    const auto writes = settings.writes;
    EXPECT_FALSE(std::get<ControlEffect>(control.apply_preset({"builtin:flat"})).changed);
    EXPECT_EQ(settings.writes, writes);

    ASSERT_TRUE(std::get<ControlEffect>(control.apply_preset({"builtin:rock"})).changed);
    ASSERT_TRUE(editor.set_independent(true));
    editor.select_channel(1);
    const auto other = editor.workspace().modes[static_cast<std::size_t>(editor.mode())].program();
    const auto scope = preset_editor_scope(editor);
    ASSERT_TRUE(std::get<ControlEffect>(control.apply_preset({"builtin:pop"}, scope)).changed);
    EXPECT_EQ(editor.program().count, 15);
    for (const auto& band : other.view()) {
        if (band.channel != 1) {
            const auto& full =
                editor.workspace().modes[static_cast<std::size_t>(editor.mode())].program();
            EXPECT_NE(std::ranges::find(full.view(), band), full.view().end());
        }
    }
    ASSERT_TRUE(std::get<ControlEffect>(control.apply_preset({"builtin:flat"}, scope)).changed);
    EXPECT_EQ(editor.program().count, 0);
}

TEST_F(PlayerControlTest, PresetSaveFailureKeepsTheAudibleEditAndItsUndo)
{
    EqualizerControl editor{playback, settings};
    PlayerControl control{playback, volume};
    control.bind_equalizer(editor.handle());
    const auto before = editor.workspace();
    settings.fail = true;
    const auto result = std::get<ControlEffect>(control.apply_preset({"builtin:ambient"}));
    EXPECT_TRUE(result.changed);
    EXPECT_EQ(result.durability, ControlDurability::failed);
    EXPECT_EQ(editor.program().count, 15);
    settings.fail = false;
    ASSERT_TRUE(editor.undo());
    EXPECT_EQ(editor.workspace(), before);
}

TEST_F(PlayerControlTest, CompletingAnEditorGestureMayRejectOrRetireThePresetRequest)
{
    enum class Action {
        fail,
        retire,
        comparison,
        edit,
        close,
    };
    for (const auto action :
        {Action::fail, Action::retire, Action::comparison, Action::edit, Action::close}) {
        HookedSettings writer;
        auto editor = std::make_unique<EqualizerControl>(playback, writer);
        PlayerControl control{playback, volume};
        control.bind_equalizer(editor->handle());
        editor->begin_edit();
        editor->set_band_gain(0, editor->band_gain(0) + .25F);
        writer.callback = [&] {
            switch (action) {
            case Action::fail:
                throw std::runtime_error{"store unavailable"};
            case Action::retire:
                editor.reset();
                break;
            case Action::comparison:
                EXPECT_TRUE(editor->select_comparison(1));
                break;
            case Action::edit:
                editor->set_band_gain(0, editor->band_gain(0) + .25F);
                break;
            case Action::close:
                playback.stop_accepting();
                break;
            }
        };

        const auto result = control.apply_preset({"builtin:jazz"});
        if (action == Action::fail) {
            const auto effect = std::get<ControlEffect>(result);
            EXPECT_FALSE(effect.changed);
            EXPECT_EQ(effect.durability, ControlDurability::failed);
        } else {
            const auto error = std::get<ControlError>(result);
            EXPECT_EQ(error,
                action == Action::retire      ? ControlError::shutting_down
                    : action == Action::close ? ControlError::unavailable
                                              : ControlError::stale_target);
        }
    }
}

TEST_F(PlayerControlTest, SavedProgramsUseIdentityCompatibilityAndFullProgramSemantics)
{
    PresetStore store;
    EqualizerPresets library{store, 12};
    auto program = std::make_shared<audio::EqualizerProgram>();
    program->tones.warmth = 2;
    program->count = 1;
    program->bands[0] = {.id = {7}, .gain_db = 3};
    ASSERT_TRUE(library.save({.name = "Original", .program = program}));
    const auto id = library.values().back().id;
    auto surround = std::make_shared<audio::EqualizerProgram>(*program);
    surround->independent = true;
    ASSERT_TRUE(library.save(
        {.name = "Surround", .mode = audio::EqualizerMode::surround, .program = surround}
    ));
    EqualizerControl editor{playback, settings, &library};
    editor.set_enabled(false);
    PlayerControl control{playback, volume};
    control.bind_equalizer(editor.handle());
    ASSERT_TRUE(library.rename(id, "Renamed"));
    ASSERT_TRUE(std::get<ControlEffect>(control.apply_preset(id)).changed);
    EXPECT_EQ(editor.program().tones.warmth, 2);
    EXPECT_EQ(editor.program().bands[0].id.value, 7);
    EXPECT_FALSE(editor.enabled());
    EXPECT_EQ(std::get<ControlError>(control.apply_preset(library.values().back().id)),
        ControlError::incompatible_mode);

    ASSERT_TRUE(library.remove(id));
    ASSERT_TRUE(library.save({.name = "Original", .program = program}));
    EXPECT_EQ(std::get<ControlError>(control.apply_preset(id)), ControlError::not_found);
}

TEST_F(PlayerControlTest, SavedIndependentProgramsRetainEveryRouteInDetectedOutputModes)
{
    const std::array formats{
        pcm::StreamSpec{.num_channels = 1, .channel_layout = pcm::ChannelLayout::mono  },
        pcm::StreamSpec{.num_channels = 2, .channel_layout = pcm::ChannelLayout::stereo},
        pcm::StreamSpec{.num_channels = 6,
                        .channel_layout = pcm::ChannelLayout::five_point_one_side      }
    };
    for (const auto spec : formats) {
        PlaybackService service{wiola::testing::passive_output,
            wiola::testing::FakeMediaProvider::decoder_only([spec](const auto&, const auto&) {
                return media::DecoderOpenResult{
                    std::make_unique<wiola::testing::FakeDecoder>(pcm::Frames{4096}, spec)};
            })};
        ASSERT_TRUE(load(service));
        Settings writer;
        VolumeControl listener{service, writer};
        PresetStore store;
        EqualizerPresets library{store, 12};
        EqualizerControl editor{service, writer, &library};
        ASSERT_TRUE(editor.set_independent(true));
        auto program = std::make_shared<audio::EqualizerProgram>(
            editor.workspace().modes[static_cast<std::size_t>(editor.mode())].program()
        );
        for (auto& band : program->bands)
            if (band.channel)
                band.gain_db = static_cast<float>(*band.channel) / 2;
        ASSERT_TRUE(library.save({.name = "Channels", .mode = editor.mode(), .program = program}));
        ASSERT_TRUE(editor.reset());
        PlayerControl control{service, listener};
        control.bind_equalizer(editor.handle());

        ASSERT_TRUE(std::get<ControlEffect>(control.apply_preset(library.values()[0].id)).changed);
        EXPECT_EQ(editor.workspace().modes[static_cast<std::size_t>(editor.mode())].program(),
            *program);
        EXPECT_EQ(editor.stream_spec().num_channels, spec.num_channels);
    }
}

TEST_F(PlayerControlTest, PresetStateFollowsEditsUndoLibraryChangesAndIndependentRoutes)
{
    ASSERT_TRUE(load(playback));
    PresetStore store;
    EqualizerPresets library{store, 12};
    EqualizerControl editor{playback, settings, &library};
    PlayerControl control{playback, volume};
    control.bind_equalizer(editor.handle());
    ASSERT_TRUE(editor.set_independent(true));
    ASSERT_TRUE(std::get<ControlEffect>(control.apply_preset({"builtin:rock"})).changed);
    EXPECT_EQ(control.state().equalizer->matched, EqualizerPresetId{"builtin:rock"});
    editor.select_channel(1);
    editor.set_band_gain(0, 3);
    EXPECT_FALSE(control.state().equalizer->matched);
    EXPECT_FALSE(
        std::get<PresetCatalog>(control.preset_catalog(preset_editor_scope(editor))).state.matched
    );
    ASSERT_TRUE(editor.undo());
    EXPECT_EQ(control.state().equalizer->matched, EqualizerPresetId{"builtin:rock"});
    const auto& comparison = editor.workspace().modes[static_cast<std::size_t>(editor.mode())];
    ASSERT_TRUE(library.save(
        {.name = "Mine", .mode = editor.mode(), .program = comparison.versions[comparison.active]}
    ));
    const auto id = library.values().front().id;
    EXPECT_EQ(control.state().equalizer->matched, id);
    ASSERT_TRUE(library.rename(id, "Renamed"));
    EXPECT_EQ(control.state().equalizer->matched, id);
    ASSERT_TRUE(library.remove(id));
    EXPECT_EQ(control.state().equalizer->matched, EqualizerPresetId{"builtin:rock"});
}

TEST_F(PlayerControlTest, PresetStateQueriesValidateCapturedScopesAndOwnTheirCachedResults)
{
    PlayerControl control{playback, volume};
    EXPECT_EQ(std::get<ControlError>(control.preset_state()), ControlError::unavailable);
    EqualizerControl editor{playback, settings};
    control.bind_equalizer(editor.handle());
    ASSERT_TRUE(std::get<ControlEffect>(control.apply_preset({"builtin:rock"})).changed);
    const auto scope = preset_editor_scope(editor);
    const auto first = std::get<PresetState>(control.preset_state(scope));
    EXPECT_EQ(first.matched, EqualizerPresetId{"builtin:rock"});
    EXPECT_EQ(std::get<PresetState>(control.preset_state(scope)), first);
    auto stale = scope;
    stale.comparison = 2;
    EXPECT_EQ(std::get<ControlError>(control.preset_state(stale)), ControlError::invalid_argument);
    EXPECT_EQ(std::get<ControlError>(control.preset_catalog(stale)),
        ControlError::invalid_argument);
    playback.stop_accepting();
    EXPECT_EQ(std::get<ControlError>(control.preset_state()), ControlError::shutting_down);
    EXPECT_EQ(first.matched, EqualizerPresetId{"builtin:rock"});
}

TEST_F(PlayerControlTest, EqualizerBypassIsExplicitIdempotentAndIndependentOfSoundIdentity)
{
    PlayerControl control{playback, volume};
    EXPECT_EQ(std::get<ControlError>(control.set_equalizer_enabled(false)),
        ControlError::unavailable);
    EqualizerControl editor{playback, settings};
    control.bind_equalizer(editor.handle());
    ASSERT_TRUE(std::get<ControlEffect>(control.apply_preset({"builtin:jazz"})).changed);
    const auto sound = editor.program();
    EXPECT_TRUE(std::get<ControlEffect>(control.set_equalizer_enabled(false)).changed);
    const auto writes = settings.writes;
    EXPECT_FALSE(std::get<ControlEffect>(control.set_equalizer_enabled(false)).changed);
    EXPECT_EQ(settings.writes, writes);
    EXPECT_EQ(control.state().equalizer->matched, EqualizerPresetId{"builtin:jazz"});
    EXPECT_FALSE(control.state().equalizer->enabled);
    ASSERT_TRUE(std::get<ControlEffect>(control.apply_preset({"builtin:rock"})).changed);
    EXPECT_FALSE(editor.enabled());
    EXPECT_TRUE(std::get<ControlEffect>(control.set_equalizer_enabled(true)).changed);
    EXPECT_NE(editor.program(), sound);
    EXPECT_EQ(control.state().equalizer->matched, EqualizerPresetId{"builtin:rock"});
    playback.stop_accepting();
    EXPECT_EQ(std::get<ControlError>(control.set_equalizer_enabled(false)),
        ControlError::shutting_down);
}

TEST_F(PlayerControlTest, BufferedPreferencesRemainPendingAndSemanticWritesMayDisposeTheClient)
{
    HookedSettings writer;
    writer.durable = false;
    VolumeControl listener{playback, writer};
    EqualizerControl editor{playback, writer};
    auto control = std::make_unique<PlayerControl>(playback, listener);
    control->bind_equalizer(editor.handle());
    EXPECT_EQ(std::get<ControlEffect>(control->apply_preset({"builtin:rock"})).durability,
        ControlDurability::pending);
    EXPECT_EQ(std::get<ControlEffect>(control->set_volume(40)).durability,
        ControlDurability::pending);
    const auto handle = control->handle();
    writer.callback = [&] {
        control.reset();
    };
    const auto accepted = handle.get()->set_volume(60);
    EXPECT_EQ(control, nullptr);
    EXPECT_EQ(handle.get(), nullptr);
    EXPECT_TRUE(std::get<ControlEffect>(accepted).changed);
    EXPECT_EQ(std::get<ControlEffect>(accepted).durability, ControlDurability::pending);
    EXPECT_EQ(listener.position(), 60);
}

TEST(PlayerControlOwners, SemanticWritesMayRetireTheEntireNativeControlComposition)
{
    PlaybackService playback{wiola::testing::passive_output,
        wiola::testing::FakeMediaProvider::decoder_only([](const auto&, const auto&) {
            return media::DecoderOpenResult{std::make_unique<wiola::testing::FakeDecoder>()};
        })};

    struct Owners {
        explicit Owners(PlaybackService& playback)
            : volume{playback, writer}
            , editor{playback, writer}
            , control{playback, volume}
        {
            volume.apply_restored(volume.scale().full_position, false);
            control.bind_equalizer(editor.handle());
        }

        HookedSettings writer;
        VolumeControl volume;
        EqualizerControl editor;
        PlayerControl control;
    };

    for (const bool preset : {false, true}) {
        auto owners = std::make_unique<Owners>(playback);
        const auto client = owners->control.handle();
        const auto expected_gain = owners->volume.scale().gain_of(40);
        owners->writer.callback = [&] {
            owners.reset();
        };
        const auto result =
            preset ? client.get()->apply_preset({"builtin:rock"}) : client.get()->set_volume(40);
        EXPECT_EQ(owners, nullptr);
        EXPECT_EQ(client.get(), nullptr);
        const auto effect = std::get<ControlEffect>(result);
        EXPECT_TRUE(effect.changed);
        EXPECT_EQ(effect.durability, ControlDurability::saved);
        if (preset)
            EXPECT_EQ(playback.equalizer_program().count, 15);
        else
            EXPECT_FLOAT_EQ(playback.volume(), expected_gain);
    }
}

TEST(PlayerControlOwners, OutputModeChangesDuringGesturePersistenceRejectTheCapturedPreset)
{
    std::atomic<std::size_t> channels{2};
    PlaybackService service{wiola::testing::passive_output,
        wiola::testing::FakeMediaProvider::decoder_only([&](const auto&, const auto&) {
            const auto count = channels.load();
            const pcm::StreamSpec spec{.num_channels = count,
                .channel_layout =
                    count == 1 ? pcm::ChannelLayout::mono : pcm::ChannelLayout::stereo};
            return media::DecoderOpenResult{
                std::make_unique<wiola::testing::FakeDecoder>(pcm::Frames{48000}, spec)};
        })};
    ASSERT_TRUE(load(service));
    HookedSettings writer;
    VolumeControl listener{service, writer};
    EqualizerControl editor{service, writer};
    PlayerControl control{service, listener};
    control.bind_equalizer(editor.handle());
    const auto mono =
        editor.workspace().modes[static_cast<std::size_t>(audio::EqualizerMode::mono)].program();
    editor.begin_edit();
    editor.set_band_gain(0, 1);
    writer.callback = [&] {
        channels.store(1);
        static_cast<void>(service.open({
            {"test", "mono", "Mono"}
        }));
        EXPECT_TRUE(complete_load(service));
    };

    EXPECT_EQ(std::get<ControlError>(control.apply_preset({"builtin:rock"})),
        ControlError::incompatible_mode);
    EXPECT_EQ(editor.mode(), audio::EqualizerMode::mono);
    EXPECT_EQ(
        editor.workspace().modes[static_cast<std::size_t>(audio::EqualizerMode::mono)].program(),
        mono
    );
}

TEST_F(PlayerControlTest, ReaffirmingTheAcceptedSoundEndsTemporaryAuditionWithoutAnotherEdit)
{
    ASSERT_TRUE(load(playback));
    EqualizerControl editor{playback, settings};
    PlayerControl control{playback, volume};
    control.bind_equalizer(editor.handle());
    ASSERT_TRUE(std::get<ControlEffect>(control.apply_preset({"builtin:rock"})).changed);
    ASSERT_TRUE(std::get<ControlEffect>(control.set_equalizer_enabled(false)).changed);
    const auto accepted = editor.workspace();
    const auto writes = settings.writes;
    for (const bool preset : {false, true}) {
        ASSERT_TRUE(editor.audition(editor.program().bands[4].id));
        ASSERT_TRUE(editor.auditioning());
        const auto result =
            preset ? control.apply_preset({"builtin:rock"}) : control.set_equalizer_enabled(false);
        const auto effect = std::get<ControlEffect>(result);
        EXPECT_TRUE(effect.changed);
        EXPECT_EQ(effect.durability, ControlDurability::not_required);
        EXPECT_FALSE(editor.auditioning());
        EXPECT_EQ(editor.workspace(), accepted);
        EXPECT_EQ(settings.writes, writes);
    }
    EXPECT_FALSE(std::get<ControlEffect>(control.set_equalizer_enabled(false)).changed);
}

} // namespace wiola::app::test
