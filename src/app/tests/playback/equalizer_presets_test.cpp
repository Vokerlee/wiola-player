#include <wiola/app/playback/equalizer_presets.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace {

using namespace wiola;

struct Store final : app::EqualizerPresetStore {
    std::vector<app::EqualizerPreset> values;
    bool fail{};
    bool throw_write{};

    std::vector<app::EqualizerPreset> read_presets(float) const override { return values; }

    bool write_presets(const std::vector<app::EqualizerPreset>& proposed) override
    {
        if (throw_write)
            throw std::runtime_error{"store unavailable"};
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

TEST(EqualizerPresets, BuiltinIdentitiesHaveNoPresentationOrEnumOrderDependency)
{
    const auto catalog = app::builtin_equalizer_presets();
    ASSERT_EQ(catalog.size(), 13);
    const auto* flat = app::builtin_equalizer_preset({"builtin:flat"});
    ASSERT_NE(flat, nullptr);
    EXPECT_FALSE(flat->genre);
    EXPECT_EQ(app::builtin_equalizer_preset({"builtin:rock"})->genre, app::EqualizerGenre::rock);
    EXPECT_EQ(app::builtin_equalizer_preset({"Custom sound"}), nullptr);

    for (const auto& preset : catalog) {
        EXPECT_EQ(std::ranges::count(catalog, preset.id, &app::BuiltinEqualizerPreset::id), 1);
        if (preset.genre)
            EXPECT_EQ(std::ranges::count(app::genre_equalizer_presets(), *preset.genre,
                          &app::GenreEqualizerPreset::genre),
                1);
    }
}

TEST(EqualizerPresets, LegacyIdentityMigrationPreservesSoundsAndReportsFailedPersistence)
{
    Store store;
    store.values = {preset("Legacy")};
    store.fail = true;
    app::EqualizerPresets library{store, 12};
    ASSERT_EQ(library.values().size(), 1);
    EXPECT_TRUE(library.values()[0].id.saved());
    EXPECT_FALSE(library.identities_persisted());
    EXPECT_TRUE(store.values[0].id.value.empty());
    const auto id = library.values()[0].id;

    store.fail = false;
    ASSERT_TRUE(library.rename("Legacy", "Kept"));
    EXPECT_TRUE(library.identities_persisted());
    app::EqualizerPresets restarted{store, 12};
    EXPECT_EQ(restarted.values()[0].id, id);
    EXPECT_EQ(restarted.values()[0].program, library.values()[0].program);
}

TEST(EqualizerPresets, IdentitySurvivesEditsWhileCopiesAndNameReuseGetFreshIdentities)
{
    Store store;
    app::EqualizerPresets library{store, 12};
    ASSERT_TRUE(library.save(preset("Original")));
    const auto original = library.values().front().id;
    auto copy = *library.find(original);
    copy.name = "Copy";
    ASSERT_TRUE(library.save(copy));
    const auto copied = library.find("Copy")->id;
    EXPECT_NE(original, copied);
    ASSERT_TRUE(library.rename(original, "Renamed"));
    ASSERT_TRUE(library.move(original, 1));
    EXPECT_EQ(library.values().back().id, original);

    store.fail = true;
    EXPECT_FALSE(library.rename(original, "Lost"));
    EXPECT_FALSE(library.move(original, 0));
    EXPECT_FALSE(library.remove(original));
    EXPECT_EQ(library.find(original)->name, "Renamed");
    store.fail = false;
    ASSERT_TRUE(library.remove(original));
    ASSERT_TRUE(library.save(preset("Renamed")));
    EXPECT_EQ(library.find(original), nullptr);
    EXPECT_FALSE(library.rename(original, "Stale"));
    EXPECT_FALSE(library.remove(original));
    EXPECT_FALSE(library.move(original, 0));
    EXPECT_NE(library.find("Renamed")->id, original);
}

TEST(EqualizerPresets, ThrowingMigrationWriterRetainsSoundsUntilAnExplicitSuccessfulCommit)
{
    Store store;
    store.values = {preset("Legacy")};
    const auto sound = store.values[0].program;
    store.throw_write = true;
    app::EqualizerPresets library{store, 12};
    ASSERT_EQ(library.values().size(), 1);
    EXPECT_EQ(library.values()[0].program, sound);
    EXPECT_FALSE(library.identities_persisted());
    const auto id = library.values()[0].id;
    EXPECT_TRUE(id.saved());
    store.throw_write = false;
    ASSERT_TRUE(library.rename(id, "Durable"));
    EXPECT_TRUE(library.identities_persisted());
    EXPECT_EQ((app::EqualizerPresets{store, 12}.values()[0].id), id);
}

TEST(EqualizerPresets, ImportIntoAnotherLibraryCreatesANewIdentityWithoutChangingTheSound)
{
    Store original_store, imported_store;
    app::EqualizerPresets original{original_store, 12};
    app::EqualizerPresets imported{imported_store, 12};
    ASSERT_TRUE(original.save(preset("Portable")));
    const auto source = original.values().front();
    ASSERT_TRUE(imported.save(source));
    ASSERT_EQ(imported.values().size(), 1);
    EXPECT_NE(imported.values().front().id, source.id);
    EXPECT_EQ(imported.values().front().name, source.name);
    EXPECT_EQ(imported.values().front().program, source.program);
    EXPECT_EQ(original.values().front().id, source.id);
}

TEST(EqualizerPresets, CorruptOrDuplicateRestoredIdentitiesAreRejectedWithoutRewritingTheStore)
{
    Store store;
    auto first = preset("First");
    first.id = {"saved:0123456789abcdef0123456789abcdef"};
    auto duplicate = first;
    duplicate.name = "Second";
    store.values = {first, duplicate};
    EXPECT_TRUE((app::EqualizerPresets{store, 12}.values().empty()));
    ASSERT_EQ(store.values.size(), 2);
    EXPECT_EQ(store.values[0].id, first.id);
    EXPECT_EQ(store.values[1].id, first.id);

    auto invalid = first;
    invalid.id.value.back() = 'g';
    EXPECT_FALSE(invalid.valid(12));
    store.values = {invalid};
    EXPECT_TRUE((app::EqualizerPresets{store, 12}.values().empty()));
    EXPECT_EQ(store.values[0].id, invalid.id);
}

TEST(EqualizerPresets, GenreCurvesAreDistinctBoundedAndOnlyReplaceTheRequestedBands)
{
    const auto genres = app::genre_equalizer_presets();
    ASSERT_EQ(genres.size(), 12U);
    audio::EqualizerProgram original;
    original.enabled = false;
    original.tones = {.bass = 2.F, .warmth = -1.F, .brightness = .5F};
    original.count = 1;
    original.bands[0].gain_db = 4.F;

    for (const auto& genre : genres) {
        EXPECT_EQ(std::ranges::count(genres, genre.genre, &app::GenreEqualizerPreset::genre), 1);
        EXPECT_FALSE(genre.matches(original));
        const auto applied = genre.apply_to(original);
        EXPECT_TRUE(applied.valid(12));
        EXPECT_TRUE(genre.matches(applied));
        EXPECT_EQ(applied.count, 15U);
        EXPECT_EQ(applied.tones, original.tones);
        EXPECT_EQ(applied.enabled, original.enabled);
        EXPECT_EQ(applied.independent, original.independent);

        for (const auto& band : applied.view()) {
            EXPECT_LE(std::abs(band.gain_db), 3.F);
            EXPECT_FALSE(band.channel);
            EXPECT_EQ(std::ranges::count(applied.view(), band.id, &audio::EqualizerBand::id), 1);
            EXPECT_TRUE(band.response_db({}, band.frequency).has_value());
        }
        for (const auto& other : genres)
            EXPECT_EQ(other.matches(applied), other.genre == genre.genre);

        auto edited = applied;
        edited.bands[0].gain_db += .1F;
        EXPECT_FALSE(genre.matches(edited));
    }
}

TEST(EqualizerPresets, DenseGenreBandsCoverTheAudibleRangeWithoutExcessiveOverlap)
{
    for (const auto& genre : app::genre_equalizer_presets()) {
        const auto curve = genre.apply_to({});
        EXPECT_DOUBLE_EQ(curve.bands.front().frequency.hz(), 25);
        EXPECT_NEAR(curve.view().back().frequency.hz(), 16127, 1);
        const auto ratio = std::cbrt(4.0);
        for (std::size_t band = 1; band < curve.count; ++band) {
            EXPECT_NEAR(curve.bands[band].frequency.hz() / curve.bands[band - 1].frequency.hz(),
                ratio, 1e-12);
            EXPECT_GT(curve.bands[band].quality, 2);
        }
        for (const double rate : {44100., 48000., 96000.}) {
            const pcm::StreamSpec spec{.sample_rate = units::Frequency{rate}};
            for (int step = 0; step <= 128; ++step) {
                const units::Frequency frequency{20 * std::pow(1000., step / 128.)};
                double combined_db{};
                for (const auto& band : curve.view()) {
                    const auto response = band.response_db(spec, frequency);
                    ASSERT_TRUE(response.has_value());
                    combined_db += *response;
                }
                EXPECT_LT(std::abs(combined_db), 5)
                    << "genre " << static_cast<int>(genre.genre) << " at " << frequency.hz()
                    << " Hz, " << rate << " Hz sample rate";
            }
        }
    }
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

TEST(EqualizerPresets, ReorderingPersistsAndInvalidOrFailedMovesKeepTheAcceptedOrder)
{
    Store store;
    store.values = {preset("A"), preset("B"), preset("C")};
    app::EqualizerPresets library{store, 12};
    EXPECT_TRUE(library.move("C", 0));
    EXPECT_EQ(library.values()[0].name, "C");
    EXPECT_EQ(library.values()[1].name, "A");
    EXPECT_TRUE(library.move("C", 2));
    EXPECT_EQ(library.values()[0].name, "A");
    EXPECT_EQ(library.values()[2].name, "C");
    EXPECT_TRUE(library.move("B", 0));
    EXPECT_EQ((app::EqualizerPresets{store, 12}.values()[0].name), "B");
    EXPECT_FALSE(library.move("missing", 0));
    EXPECT_FALSE(library.move("A", 3));
    store.fail = true;
    EXPECT_TRUE(library.move("B", 0));
    EXPECT_FALSE(library.move("B", 2));
    EXPECT_EQ(library.values()[0].name, "B");
    EXPECT_EQ(store.values[0].name, "B");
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
