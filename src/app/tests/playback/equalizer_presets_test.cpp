#include <wiola/app/playback/equalizer_presets.hpp>

#include <gtest/gtest.h>

namespace {

using namespace wiola;

struct Store final : app::EqualizerPresetStore {
    std::vector<app::EqualizerPreset> values;
    bool fail{};

    std::vector<app::EqualizerPreset> read_presets(float) const override { return values; }

    bool write_presets(const std::vector<app::EqualizerPreset>& proposed) override
    {
        if (fail)
            return false;
        values = proposed;
        return true;
    }
};

app::EqualizerPreset preset(std::string name)
{
    return {.name = std::move(name), .program = std::make_shared<const audio::EqualizerProgram>()};
}

TEST(EqualizerPresets, OwnedLibrarySupportsSaveRenameDuplicateDeleteAndRestart)
{
    Store store;
    app::EqualizerPresets library{store, 12};
    EXPECT_TRUE(library.save(preset("Мой звук")));
    EXPECT_FALSE(library.save(preset("Мой звук")));
    auto copy = *library.find("Мой звук");
    copy.name = "Copy";
    EXPECT_TRUE(library.save(copy));
    EXPECT_TRUE(library.rename("Copy", "Second"));
    EXPECT_FALSE(library.rename("Second", "Мой звук"));
    EXPECT_FALSE(library.rename("missing", "New"));
    EXPECT_FALSE(library.rename("Second", ""));
    EXPECT_FALSE(library.remove("missing"));
    EXPECT_TRUE(library.remove("Мой звук"));
    app::EqualizerPresets restored{store, 12};
    ASSERT_EQ(restored.values().size(), 1U);
    EXPECT_EQ(restored.values()[0].name, "Second");
    EXPECT_EQ(restored.values()[0].program, copy.program);
}

TEST(EqualizerPresets, InvalidDataAndFailedSavingNeverReplaceTheLibrary)
{
    Store store;
    app::EqualizerPresets library{store, 12};
    ASSERT_TRUE(library.save(preset("Kept")));
    store.fail = true;
    EXPECT_FALSE(library.save(preset("Lost")));
    EXPECT_FALSE(library.rename("Kept", "Lost"));
    EXPECT_FALSE(library.remove("Kept"));
    EXPECT_NE(library.find("Kept"), nullptr);
    EXPECT_EQ(library.find("Lost"), nullptr);
    auto invalid = preset("");
    EXPECT_FALSE(library.save(invalid));
    invalid.name = "\t";
    EXPECT_FALSE(invalid.valid(12));
    invalid.name = std::string(241, 'x');
    EXPECT_FALSE(invalid.valid(12));
    invalid = preset("Invalid");
    invalid.mode = static_cast<audio::EqualizerMode>(-1);
    EXPECT_FALSE(invalid.valid(12));
    invalid.mode = audio::EqualizerMode::count;
    EXPECT_FALSE(invalid.valid(12));
    invalid.mode.reset();
    invalid.program.reset();
    EXPECT_FALSE(invalid.valid(12));
    store.values = {preset("Duplicate"), preset("Duplicate")};
    EXPECT_TRUE((app::EqualizerPresets{store, 12}.values().empty()));
    store.values = {preset("")};
    EXPECT_TRUE((app::EqualizerPresets{store, 12}.values().empty()));
    store.values.assign(app::EqualizerPresets::capacity + 1, preset("Overflow"));
    EXPECT_TRUE((app::EqualizerPresets{store, 12}.values().empty()));
}

TEST(EqualizerPresets, IndependentPresetsDeclareTheirModeAndCapacityIsBounded)
{
    auto value = preset("Surround");
    auto program = std::make_shared<audio::EqualizerProgram>();
    program->independent = true;
    value.program = program;
    EXPECT_FALSE(value.valid(12));
    value.mode = audio::EqualizerMode::surround;
    EXPECT_TRUE(value.valid(12));
    EXPECT_TRUE(value.supports(audio::EqualizerMode::surround));
    EXPECT_FALSE(value.supports(audio::EqualizerMode::stereo));
    EXPECT_TRUE(preset("Linked").supports(audio::EqualizerMode::mono));
    Store store;
    app::EqualizerPresets library{store, 12};
    for (std::size_t index = 0; index < app::EqualizerPresets::capacity; ++index)
        ASSERT_TRUE(library.save(preset(std::to_string(index))));
    EXPECT_FALSE(library.save(preset("Overflow")));
}

} // namespace
