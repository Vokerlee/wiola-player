#include <wiola/app/playback/equalizer_history.hpp>

#include <gtest/gtest.h>

namespace {

using namespace wiola;
using audio::EqualizerMode;

app::EqualizerWorkspace workspace()
{
    return app::EqualizerWorkspace::from_settings(audio::EqualizerSettings::defaults({}));
}

app::EqualizerComparison changed(app::EqualizerComparison state, float gain)
{
    auto program = std::make_shared<audio::EqualizerProgram>(state.program());
    program->bands[0].gain_db = gain;
    state.versions[state.active] = std::move(program);
    return state;
}

TEST(EqualizerWorkspace, MigratesLegacyAcrossModesAndKeepsBothSlotsOwned)
{
    auto settings = audio::EqualizerSettings::defaults({});
    settings.per_layout = false;
    settings.programs[0].bands[0].gain_db = 3.0F;
    const auto value = app::EqualizerWorkspace::from_settings(settings);
    ASSERT_TRUE(value.valid(12));

    for (const auto& mode : value.modes) {
        EXPECT_EQ(*mode.versions[0], settings.programs[0]);
        EXPECT_EQ(mode.versions[0], mode.versions[1]);
    }

    EXPECT_TRUE(value.effective_settings().per_layout);
    EXPECT_EQ(value.effective_settings().programs[3], settings.programs[0]);
    auto invalid = value;
    invalid.modes[0].active = 2;
    EXPECT_FALSE(invalid.valid(12));
    invalid = value;
    invalid.modes[0].versions[1].reset();
    EXPECT_FALSE(invalid.valid(12));
    EXPECT_NE(invalid, value);
}

TEST(EqualizerHistory, UndoAndRedoNeverTouchOtherModes)
{
    app::EqualizerHistory editor{workspace()};
    const auto before = editor.workspace();
    editor.replace(EqualizerMode::stereo, changed(before.modes[1], 3));
    editor.replace(EqualizerMode::mono, changed(before.modes[0], -2));
    EXPECT_TRUE(editor.undo(EqualizerMode::stereo));
    EXPECT_EQ(editor.workspace().modes[1], before.modes[1]);
    EXPECT_FLOAT_EQ(editor.workspace().modes[0].program().bands[0].gain_db, -2);
    EXPECT_TRUE(editor.redo(EqualizerMode::stereo));
    EXPECT_FLOAT_EQ(editor.workspace().modes[1].program().bands[0].gain_db, 3);
    EXPECT_FALSE(editor.redo(EqualizerMode::stereo));
}

TEST(EqualizerHistory, WholeGestureIsOneStepAndNoOpPreservesRedo)
{
    app::EqualizerHistory editor{workspace()};
    const auto before = editor.workspace();
    editor.begin(EqualizerMode::stereo);

    for (float gain : {1, 2, 3})
        editor.replace(EqualizerMode::stereo, changed(editor.workspace().modes[1], gain));

    EXPECT_TRUE(editor.grouped());
    EXPECT_TRUE(editor.can_undo(EqualizerMode::stereo));
    editor.finish();
    ASSERT_TRUE(editor.undo(EqualizerMode::stereo));
    EXPECT_EQ(editor.workspace(), before);
    EXPECT_FALSE(editor.can_undo(EqualizerMode::stereo));
    editor.replace(EqualizerMode::stereo, before.modes[1]);
    EXPECT_TRUE(editor.can_redo(EqualizerMode::stereo));
    EXPECT_TRUE(editor.redo(EqualizerMode::stereo));
    EXPECT_FLOAT_EQ(editor.workspace().modes[1].program().bands[0].gain_db, 3);
    ASSERT_TRUE(editor.undo(EqualizerMode::stereo));
    editor.replace(EqualizerMode::stereo, changed(editor.workspace().modes[1], -3));
    EXPECT_FALSE(editor.can_redo(EqualizerMode::stereo));
}

TEST(EqualizerHistory, CancelledGestureAndModeSwitchKeepHistoryConsistent)
{
    app::EqualizerHistory editor{workspace()};
    const auto before = editor.workspace();
    editor.begin(EqualizerMode::stereo);
    editor.replace(EqualizerMode::stereo, changed(before.modes[1], 3));
    editor.replace(EqualizerMode::stereo, before.modes[1]);
    editor.finish();
    EXPECT_FALSE(editor.can_undo(EqualizerMode::stereo));
    EXPECT_FALSE(editor.undo(EqualizerMode::stereo));
    editor.begin(EqualizerMode::stereo);
    editor.replace(EqualizerMode::stereo, changed(before.modes[1], 3));
    editor.replace(EqualizerMode::surround, changed(before.modes[2], 4));
    EXPECT_FALSE(editor.grouped());
    EXPECT_TRUE(editor.undo(EqualizerMode::stereo));
    EXPECT_TRUE(editor.undo(EqualizerMode::surround));
    EXPECT_EQ(editor.workspace(), before);
}

TEST(EqualizerHistory, ComparisonSlotsAndFlatResetAreUndoableAndBounded)
{
    app::EqualizerHistory editor{workspace()};
    const auto before = editor.workspace().modes[1];
    auto comparison = changed(before, 3);
    comparison.active = 1;
    editor.replace(EqualizerMode::stereo, comparison);
    EXPECT_EQ(editor.workspace().effective_settings().programs[1], before.program());
    editor.replace(EqualizerMode::stereo, changed(comparison, -3));
    editor.replace(EqualizerMode::stereo, before);
    ASSERT_TRUE(editor.undo(EqualizerMode::stereo));
    EXPECT_EQ(editor.workspace().modes[1].active, 1U);
    EXPECT_FLOAT_EQ(editor.workspace().modes[1].program().bands[0].gain_db, -3);

    for (std::size_t step = 0; step < app::EqualizerHistory::capacity + 5; ++step)
        editor.replace(EqualizerMode::stereo,
            changed(editor.workspace().modes[1], step % 2 ? 1 : 2));

    std::size_t undone{};
    while (editor.undo(EqualizerMode::stereo))
        ++undone;
    EXPECT_EQ(undone, app::EqualizerHistory::capacity);
}

TEST(EqualizerHistory, ListeningOptionsSurviveUndoAndKeepToneEditsIndependent)
{
    app::EqualizerHistory editor{workspace()};
    EXPECT_TRUE(editor.workspace().preserve_volume);
    EXPECT_FALSE(editor.workspace().match_loudness);
    auto edited = changed(editor.workspace().modes[1], 3);
    auto tone = std::make_shared<audio::EqualizerProgram>(edited.program());
    tone->tones.bass = 4;
    edited.versions[0] = tone;
    editor.replace(EqualizerMode::stereo, edited);
    editor.set_options(false, false);
    ASSERT_TRUE(editor.undo(EqualizerMode::stereo));
    EXPECT_FALSE(editor.workspace().preserve_volume);
    ASSERT_TRUE(editor.redo(EqualizerMode::stereo));
    EXPECT_EQ(editor.workspace().modes[1].program().tones.bass, 4);
    EXPECT_FALSE(editor.workspace().match_loudness);
}

} // namespace
