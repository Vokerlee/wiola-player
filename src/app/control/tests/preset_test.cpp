#include "support.hpp"

#include <wiola/app/playback/equalizer_control.hpp>

#include <algorithm>

namespace wiola::app::test {
namespace {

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

} // namespace wiola::app::test
