/**
 * @file
 * @brief Portable playback controls and typed settings writes.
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

#include <allocation_failure.hpp>
#include <fakes/decoder.hpp>
#include <fakes/output.hpp>
#include <fakes/provider.hpp>
#include <wiola/app/playback/equalizer_control.hpp>
#include <wiola/app/playback/equalizer_presets.hpp>
#include <wiola/app/playback/volume_control.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <map>
#include <mutex>
#include <semaphore>
#include <stdexcept>
#include <thread>

#if defined(QT_CORE_LIB) || defined(QT_GUI_LIB) || defined(QT_WIDGETS_LIB)
#error Portable playback composition must not depend on Qt.
#endif

namespace {

using namespace wiola;

class CapturedSettings final : public app::PlaybackSettingsWriter {
public:
    void write_volume_position(int position) override
    {
        writing();
        values.volume_position = position;
    }

    void write_boosted(bool boosted) override
    {
        writing();
        values.boosted = boosted;
    }

    void write_equalizer_program(const audio::EqualizerProgram& program) override
    {
        writing();
        values.equalizer_program = program;
        values.equalizer_enabled = program.enabled;
        bands.clear();

        for (std::size_t index = 0; index < program.count; ++index)
            bands[index] = program.bands[index].gain_db;
    }

    void write_equalizer_settings(const audio::EqualizerSettings& settings) override
    {
        write_equalizer_program(settings.for_stream(pcm::StreamSpec{}));
        values.equalizer_settings = std::make_shared<const audio::EqualizerSettings>(settings);
    }

    app::PlayerSettings values;
    std::map<std::size_t, float> bands;
    std::size_t writes{};
    bool fail{};

private:
    void writing()
    {
        if (fail)
            throw std::logic_error{"store unavailable"};
        ++writes;
    }
};

class PlaybackPreferencesPolicy : public ::testing::Test {
protected:
    app::PlaybackService playback{wiola::testing::passive_output,
        wiola::testing::FakeMediaProvider::metadata_only([](const auto&, const auto&) {
            return media::Result<media::Metadata>{media::Metadata{}};
        })};
    CapturedSettings store;
};

TEST_F(PlaybackPreferencesPolicy, StartupAppliesAllSettingsWithoutWritingThemBack)
{
    app::VolumeControl volume{playback, store};
    app::EqualizerControl equalizer{playback, store};

    volume.apply_restored(volume.scale().full_position / 2, true);

    const std::vector gains{3.0F};
    equalizer.apply_restored(false, gains);
    EXPECT_FLOAT_EQ(playback.volume(), 0.25F);
    EXPECT_TRUE(volume.boosted());
    EXPECT_FALSE(equalizer.enabled());
    EXPECT_FLOAT_EQ(equalizer.band_gain(0), gains.front());

    for (std::size_t index = 1; index < playback.equalizer_config().layout.count; ++index)
        EXPECT_FLOAT_EQ(equalizer.band_gain(index), 0.0F);

    EXPECT_EQ(store.writes, 0U);
}

TEST_F(PlaybackPreferencesPolicy, TheStoreReceivesTheClampedVolumeAndBoostState)
{
    app::VolumeControl volume{playback, store};
    volume.set_boosted(true);
    volume.set_position(volume.max_position());
    EXPECT_GT(store.values.volume_position, volume.scale().full_position);

    volume.set_boosted(false);
    EXPECT_FALSE(store.values.boosted);
    EXPECT_EQ(store.values.volume_position, volume.scale().full_position);
    EXPECT_FLOAT_EQ(playback.volume(), 1.0F);

    volume.set_position(-1);
    EXPECT_EQ(store.values.volume_position, 0);
    EXPECT_FLOAT_EQ(playback.volume(), 0.0F);
}

TEST_F(PlaybackPreferencesPolicy, TheStoreReceivesTheGainAcceptedByTheAudioPolicy)
{
    app::EqualizerControl equalizer{playback, store};
    equalizer.set_enabled(false);
    EXPECT_FALSE(store.values.equalizer_enabled);

    equalizer.set_band_gain(0, equalizer.max_band_gain() * 2);
    ASSERT_EQ(store.bands.size(), equalizer.program().count);
    EXPECT_FLOAT_EQ(store.bands.at(0), equalizer.max_band_gain());
    EXPECT_FLOAT_EQ(store.bands.at(0), playback.equalizer_band(0));
}

TEST_F(PlaybackPreferencesPolicy, AnUnknownBandNeverCreatesAPersistedSetting)
{
    app::EqualizerControl equalizer{playback, store};
    equalizer.set_band_gain(playback.equalizer_config().layout.count, 2.0F);
    EXPECT_TRUE(store.bands.empty());
    EXPECT_EQ(store.writes, 0U);
}

TEST_F(PlaybackPreferencesPolicy, AStoreFailureDoesNotRollBackAlreadyAppliedAudioSettings)
{
    app::VolumeControl volume{playback, store};
    app::EqualizerControl equalizer{playback, store};

    store.fail = true;
    EXPECT_THROW(volume.set_position(0), std::logic_error);
    EXPECT_FLOAT_EQ(playback.volume(), 0.0F);
    EXPECT_THROW(equalizer.set_enabled(false), std::logic_error);
    EXPECT_FALSE(playback.equalizer_enabled());

    store.fail = false;
    volume.set_position(volume.scale().full_position);
    equalizer.set_enabled(true);
    EXPECT_FLOAT_EQ(playback.volume(), 1.0F);
    EXPECT_TRUE(store.values.equalizer_enabled);
}

TEST_F(PlaybackPreferencesPolicy, StartupClampsAnUnboundedRestoredPositionToTheActualTravel)
{
    app::VolumeControl volume{playback, store};
    volume.apply_restored(volume.scale().full_position * 100, false);
    EXPECT_EQ(volume.position(), volume.max_position());

    volume.apply_restored(-1, true);
    EXPECT_EQ(volume.position(), 0);
    EXPECT_EQ(store.writes, 0U);
}

TEST_F(PlaybackPreferencesPolicy, FailedBoostStorageStillLeavesRuntimeVolumeWithinItsNewBounds)
{
    app::VolumeControl volume{playback, store};
    volume.set_boosted(true);
    volume.set_position(volume.max_position());
    ASSERT_GT(volume.position(), volume.scale().full_position);

    store.fail = true;

    EXPECT_THROW(volume.set_boosted(false), std::logic_error);

    EXPECT_FALSE(volume.boosted());
    EXPECT_EQ(volume.position(), volume.scale().full_position);
    EXPECT_FLOAT_EQ(playback.volume(), 1.0F);
}

template<typename Ready>
bool wait_for(Ready ready)
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{5};

    while (!ready() && std::chrono::steady_clock::now() < deadline)
        std::this_thread::yield();

    return ready();
}

bool complete_open(app::PlaybackService& playback)
{
    if (!wait_for([&] { return !playback.reading(); }))
        return false;

    playback.pump();

    return true;
}

TEST(PlaybackComposition, ProviderNamespacesRemainDistinctAcrossLoadsAndPersistedControls)
{
    const media::ResourceReference first{"driver-a", "opaque:42/../track?key=%2F", "First"};
    const media::ResourceReference second{"driver-b", first.key(), "Second"};
    CapturedSettings store;
    std::mutex decoded_mutex;
    std::vector<media::ResourceReference> decoded;
    std::weak_ptr<media::MediaProvider> retained_provider;
    {
        auto provider = std::make_shared<wiola::testing::FakeMediaProvider>(
            [&](const media::ResourceReference& resource,
                const media::OperationContext&) -> media::DecoderOpenResult {
                const std::lock_guard lock{decoded_mutex};

                decoded.push_back(resource);

                return std::unique_ptr<media::AudioDecoder>{
                    std::make_unique<wiola::testing::FakeDecoder>()};
            },
            [](const media::ResourceReference& resource, const media::OperationContext&) {
                media::Metadata metadata;
                metadata.track.title = resource.label();

                return metadata;
            }
        );
        retained_provider = provider;

        wiola::testing::FakeOutput* device{};
        app::PlaybackService playback{[&](audio::Source&) {
                                          auto output =
                                              std::make_unique<wiola::testing::FakeOutput>();
                                          device = output.get();

                                          return output;
                                      },
            provider};

        provider.reset();

        app::VolumeControl volume{playback, store};
        app::EqualizerControl equalizer{playback, store};
        const std::vector restored_gains{2.0F};

        volume.apply_restored(volume.scale().full_position / 2, false);
        equalizer.apply_restored(false, restored_gains);
        EXPECT_EQ(store.writes, 0U);

        const auto accepted = playback.open({first, second});

        ASSERT_EQ(accepted.acceptance, engine::CommandResult::accepted);
        ASSERT_TRUE(complete_open(playback));
        ASSERT_TRUE(playback.loaded());
        EXPECT_EQ(playback.track(), first);
        ASSERT_NE(device, nullptr);
        EXPECT_FLOAT_EQ(playback.volume(), 0.25F);
        EXPECT_FALSE(playback.equalizer_enabled());
        EXPECT_FLOAT_EQ(playback.equalizer_band(0), restored_gains.front());
        ASSERT_EQ(playback.play(), engine::CommandResult::accepted);
        ASSERT_TRUE(wait_for([&] { return device->num_starts() > 0; }));
        ASSERT_EQ(playback.pause(), engine::CommandResult::accepted);

        volume.set_position(volume.scale().full_position / 4);
        equalizer.set_enabled(true);
        equalizer.set_band_gain(0, 3.0F);
        ASSERT_TRUE(playback.play_track(1));
        ASSERT_TRUE(complete_open(playback));
        ASSERT_TRUE(playback.loaded());
        EXPECT_EQ(playback.track(), second);
        EXPECT_EQ(playback.track().label(), second.label());
        EXPECT_FLOAT_EQ(playback.volume(), volume.scale().gain_of(store.values.volume_position));
        EXPECT_EQ(playback.equalizer_enabled(), store.values.equalizer_enabled);
        EXPECT_FLOAT_EQ(playback.equalizer_band(0), store.bands.at(0));
        EXPECT_FALSE(retained_provider.expired());

        playback.stop_accepting();
        EXPECT_EQ(playback.open({first}).acceptance, engine::CommandResult::unavailable);
        EXPECT_EQ(playback.track(), second);
    }
    EXPECT_TRUE(retained_provider.expired());

    const std::lock_guard lock{decoded_mutex};

    ASSERT_EQ(decoded, (std::vector{first, second}));
    EXPECT_EQ(decoded.front().label(), first.label());
    EXPECT_EQ(decoded.back().label(), second.label());
}

TEST(PlaybackComposition, FailureDiagnosticsOutliveTheirProviderAndService)
{
    engine::OperationOutcomes outcomes;
    engine::OperationReceipt accepted;
    std::weak_ptr<media::MediaProvider> retained_provider;
    const std::string diagnostic{"provider-owned diagnostic with opaque key: remote:42"};
    {
        auto provider = wiola::testing::FakeMediaProvider::decoder_only(
            [detail = diagnostic](const media::ResourceReference&,
                const media::OperationContext&) -> media::DecoderOpenResult {
                return media::unexpected{
                    media::Error{.category = media::ErrorCategory::unreadable, .detail = detail}
                };
            }
        );
        retained_provider = provider;

        app::PlaybackService playback{wiola::testing::passive_output, provider};

        provider.reset();
        accepted = playback.open({
            media::ResourceReference{"custom", "remote:42", "Remote"}
        });
        ASSERT_EQ(accepted.acceptance, engine::CommandResult::accepted);
        ASSERT_TRUE(complete_open(playback));
        EXPECT_FALSE(playback.loaded());

        outcomes = playback.take_outcomes();
    }
    EXPECT_TRUE(retained_provider.expired());

    const auto failure = std::ranges::find_if(outcomes.values, [&](const auto& outcome) {
        return outcome.operation == engine::OperationKind::open && outcome.id == accepted.id;
    });

    ASSERT_NE(failure, outcomes.values.end());
    ASSERT_TRUE(failure->error);

    const auto* error = std::get_if<media::Error>(&*failure->error);

    ASSERT_NE(error, nullptr);
    EXPECT_EQ(error->category, media::ErrorCategory::unreadable);
    EXPECT_EQ(error->detail, diagnostic);
}

TEST(PlaybackComposition, DestructionCancelsAndJoinsASuppliedProviderBeforeReleasingIt)
{
    std::binary_semaphore entered{0};
    std::mutex mutex;
    std::condition_variable_any waiting;
    std::atomic<bool> cancelled{false};
    std::weak_ptr<media::MediaProvider> retained_provider;
    {
        auto provider = wiola::testing::FakeMediaProvider::decoder_only(
            [&](const media::ResourceReference&,
                const media::OperationContext& context) -> media::DecoderOpenResult {
                std::unique_lock lock{mutex};

                entered.release();
                waiting.wait(lock, context.stop, [] { return false; });
                cancelled.store(context.stop.stop_requested());

                return media::unexpected{context.error()};
            }
        );
        retained_provider = provider;

        app::PlaybackService playback{wiola::testing::passive_output, provider};

        provider.reset();

        const auto accepted = playback.open({
            media::ResourceReference{"custom", "pending", "Pending"}
        });

        ASSERT_EQ(accepted.acceptance, engine::CommandResult::accepted);
        ASSERT_TRUE(entered.try_acquire_for(std::chrono::seconds{5}));
        EXPECT_FALSE(cancelled.load());
    }
    EXPECT_TRUE(cancelled.load());
    EXPECT_TRUE(retained_provider.expired());
}

TEST_F(PlaybackPreferencesPolicy, ToneEditsKeepManualBandsAndMetersRemainAvailableWithoutSpectrum)
{
    app::EqualizerControl control{playback, store};
    EXPECT_TRUE(control.workspace().preserve_volume);
    auto route = control.program();
    const auto original = route.bands;
    route.tones.bass = 4;
    ASSERT_TRUE(control.apply_program(route));
    EXPECT_EQ(control.program().bands, original);
    ASSERT_TRUE(control.undo());
    EXPECT_EQ(control.program().tones.bass, 0);
    ASSERT_TRUE(control.redo());
    EXPECT_EQ(control.program().tones.bass, 4);
    const auto readings = control.readings();
    EXPECT_EQ(readings.input.frames, 0);
    EXPECT_EQ(readings.output.frames, 0);
    EXPECT_EQ(readings.comparison_gain, 1);
    ASSERT_TRUE(control.set_options(false, false));
    EXPECT_FALSE(control.workspace().match_loudness);
    EXPECT_FALSE(playback.equalizer_settings().preserve_volume);
}

TEST_F(PlaybackPreferencesPolicy,
    InvalidPresetsAndUnavailableBandQueriesCannotChangeAcceptedSettings)
{
    app::EqualizerControl control{playback, store};
    const auto accepted = control.workspace();
    const auto writes = store.writes;
    auto invalid = control.program();
    invalid.count = invalid.bands.size() + 1;
    EXPECT_FALSE(control.load_preset(invalid));
    EXPECT_EQ(control.workspace(), accepted);
    EXPECT_EQ(store.writes, writes);

    const auto route = control.program();
    for (std::size_t band = 0; band < route.count; ++band)
        EXPECT_EQ(control.band_center(band), route.bands[band].frequency);
    EXPECT_EQ(control.band_center(route.count), units::Frequency{});
    const units::Frequency frequency{1000};
    EXPECT_EQ(playback.equalizer_response_db(frequency),
        playback.equalizer_response_db(frequency, 0));
}

} // namespace

TEST_F(PlaybackPreferencesPolicy, CompleteProgramsArePersistedAndRejectedAfterShutdown)
{
    app::EqualizerControl control{playback, store};
    auto program = control.program();
    program.bands[0].kind = audio::FilterKind::low_shelf;
    program.bands[0].frequency = units::Frequency{80.0};
    program.bands[0].quality = 0.7;
    program.bands[0].gain_db = 3.0F;
    ASSERT_TRUE(control.apply_program(program));
    ASSERT_TRUE(store.values.equalizer_program);
    EXPECT_EQ(*store.values.equalizer_program, program);
    EXPECT_TRUE(control.band_active(0));
    EXPECT_EQ(control.stream_spec(), pcm::StreamSpec{});
    EXPECT_TRUE(control.response_db(units::Frequency{1000.0}));

    app::PlayerSettings restored;
    restored.equalizer_program = program;
    control.apply_restored(restored);
    EXPECT_EQ(control.program(), program);
    const auto writes = store.writes;
    playback.stop_accepting();
    EXPECT_FALSE(control.apply_program(program));
    EXPECT_EQ(store.writes, writes);
    EXPECT_FALSE(control.set_spectrum_enabled(true));
    EXPECT_FALSE(control.spectrum());
}

TEST(SpectrumMonitor, PublishesSpectraAndStopsBeforeReleasingCaptureDependencies)
{
    const auto before = core::Lease<audio::SpectrumCapture>::make();
    const auto after = core::Lease<audio::SpectrumCapture>::make();
    const pcm::StreamSpec spec{.sample_rate = units::Frequency{48000.0}, .num_channels = 2};
    audio::Stage::configure(before, spec);
    audio::Stage::configure(after, spec);
    app::SpectrumMonitor monitor{before, after};
    EXPECT_FALSE(monitor.snapshot());
    monitor.set_enabled(true);
    monitor.set_enabled(true);
    std::vector<float> samples(audio::SpectrumFeed::window_frames * 2, 0.25F);
    before->process(samples);
    after->process(samples);

    ASSERT_TRUE(wait_for([&] {
        const auto view = monitor.snapshot();
        return view && view->before && view->after;
    }));
    const auto first = monitor.snapshot();
    EXPECT_NEAR(first->before->bins[0].dbfs(), 20.0 * std::log10(0.25), 1e-6);

    monitor.set_smoothing(false);
    samples.assign(samples.size(), 0.5F);
    before->process(samples);
    after->process(samples);
    ASSERT_TRUE(wait_for([&] { return monitor.snapshot()->revision > first->revision; }));
    EXPECT_NEAR(monitor.snapshot()->before->bins[0].power, .25, 1e-8);

    before->reset();
    after->reset();
    ASSERT_TRUE(wait_for([&] {
        const auto view = monitor.snapshot();
        return view && !view->before && !view->after;
    }));

    EXPECT_GT(monitor.snapshot()->discontinuity, first->discontinuity);
    audio::Stage::configure(before, {.sample_rate = units::Frequency{44100.0}, .num_channels = 1});
    audio::Stage::configure(after, {.sample_rate = units::Frequency{44100.0}, .num_channels = 1});
    before->process(samples);
    after->process(samples);
    ASSERT_TRUE(wait_for([&] {
        const auto view = monitor.snapshot();
        return view && view->before && view->after && view->before->spec.num_channels == 1;
    }));
    monitor.set_enabled(false);
    EXPECT_FALSE(monitor.snapshot());
}

TEST(SpectrumMonitor, DiscardsAnalysisCompletedAfterItsSourceEpochWasReset)
{
    const auto before = core::Lease<audio::SpectrumCapture>::make();
    const auto after = core::Lease<audio::SpectrumCapture>::make();
    audio::Stage::configure(before, {});
    audio::Stage::configure(after, {});
    audio::SpectrumAnalyzer analyzer{audio::SpectrumFeed::window_frames};
    std::binary_semaphore entered{0}, resume{0};
    bool first{true};
    app::SpectrumMonitor monitor{before, after,
        [&](pcm::StreamSpec spec, std::span<const float> samples) {
            if (first) {
                first = false;
                entered.release();
                resume.acquire();
            }
            return analyzer.analyze(spec, samples);
        }};
    monitor.set_enabled(true);
    std::vector<float> samples(audio::SpectrumFeed::window_frames * 2, 0.25F);
    before->process(samples);
    after->process(samples);
    const bool started = entered.try_acquire_for(std::chrono::seconds{5});
    before->reset();
    after->reset();
    resume.release();
    ASSERT_TRUE(started);
    ASSERT_TRUE(wait_for([&] {
        const auto view = monitor.snapshot();
        return view && !view->before && !view->after;
    }));
    before->process(samples);
    after->process(samples);
    ASSERT_TRUE(wait_for([&] {
        const auto view = monitor.snapshot();
        return view && view->before && view->after;
    }));
}

TEST(SpectrumMonitor, AnalysisFailureDisablesCaptureAndPublishesAnUnavailableStatus)
{
    const auto before = core::Lease<audio::SpectrumCapture>::make();
    const auto after = core::Lease<audio::SpectrumCapture>::make();
    audio::Stage::configure(before, {});
    audio::Stage::configure(after, {});
    app::SpectrumMonitor monitor{before, after,
        [](pcm::StreamSpec, std::span<const float>) -> audio::Spectrum {
            throw std::runtime_error{"controlled analyzer failure"};
        }};
    monitor.set_enabled(true);
    std::vector<float> samples(audio::SpectrumFeed::window_frames * 2, 0.25F);
    before->process(samples);
    ASSERT_TRUE(wait_for([&] {
        const auto view = monitor.snapshot();
        return view && view->unavailable;
    }));
    monitor.set_enabled(false);
    EXPECT_FALSE(monitor.snapshot());
}

#if WIOLA_TEST_ALLOCATOR_REPLACEMENT
TEST(SpectrumMonitor, FailedWorkerStartRestoresTheUnsubscribedState)
{
    const auto before = core::Lease<audio::SpectrumCapture>::make();
    const auto after = core::Lease<audio::SpectrumCapture>::make();
    app::SpectrumMonitor monitor{before, after};
    {
        wiola::testing::AllocationFailure fail{0, wiola::testing::AllocationFailure::Mode::once};
        EXPECT_THROW(monitor.set_enabled(true), std::bad_alloc);
    }
    ASSERT_TRUE(monitor.snapshot());
    EXPECT_TRUE(monitor.snapshot()->unavailable);
    monitor.set_enabled(false);
    EXPECT_FALSE(monitor.snapshot());
}
#endif

#if WIOLA_TEST_ALLOCATOR_REPLACEMENT
TEST_F(PlaybackPreferencesPolicy, SpectrumStartupFailureBecomesARejectedApplicationCommand)
{
    app::EqualizerControl control{playback, store};
    bool accepted{true};
    {
        wiola::testing::AllocationFailure fail{0, wiola::testing::AllocationFailure::Mode::once};
        accepted = control.set_spectrum_enabled(true);
    }
    EXPECT_FALSE(accepted);
    EXPECT_TRUE(control.set_spectrum_enabled(false));
}
#endif

TEST_F(PlaybackPreferencesPolicy, ChannelEditsAreIsolatedAndResetCanBeUndone)
{
    app::EqualizerControl control{playback, store};
    const auto flat = control.program();
    control.set_band_gain(0, 3);
    ASSERT_TRUE(control.set_independent(true));
    EXPECT_TRUE(control.independent());
    control.select_channel(1);
    EXPECT_FLOAT_EQ(control.band_gain(0), 3);
    control.set_band_gain(0, -4);
    control.select_channel(0);
    EXPECT_FLOAT_EQ(control.band_gain(0), 3);
    const auto other_modes = control.workspace();
    ASSERT_TRUE(control.reset());
    EXPECT_FALSE(control.independent());
    EXPECT_EQ(control.program(), flat);
    EXPECT_EQ(control.comparison_slot(), 0U);
    ASSERT_TRUE(control.undo());
    EXPECT_TRUE(control.independent());
    control.select_channel(1);
    EXPECT_FLOAT_EQ(control.band_gain(0), -4);
    ASSERT_TRUE(control.redo());
    EXPECT_EQ(control.program(), flat);
    EXPECT_EQ(control.workspace().modes[0], other_modes.modes[0]);
    EXPECT_EQ(control.workspace().modes[2], other_modes.modes[2]);
    EXPECT_FALSE(control.select_comparison(2));
}

TEST_F(PlaybackPreferencesPolicy,
    FailedGenrePresetSaveKeepsTheAppliedSoundUndoableAndOtherRoutesIntact)
{
    app::EqualizerControl control{playback, store};
    control.set_band_gain(0, 4);
    ASSERT_TRUE(control.select_comparison(1));
    ASSERT_TRUE(control.set_independent(true));
    control.set_band_gain(0, -1);
    const auto other_channel = control.program();
    control.select_channel(1);
    control.set_band_gain(0, -3);

    auto route = control.program();
    route.enabled = false;
    route.tones = {.bass = 2, .warmth = -1, .brightness = .5F};
    ASSERT_TRUE(control.apply_program(route));
    ASSERT_TRUE(control.set_options(false, true));
    const auto before = control.workspace();
    const auto mode = static_cast<std::size_t>(control.mode());
    const auto& genre = app::genre_equalizer_presets().front();
    const auto applied = genre.apply_to(control.program());

    store.fail = true;
    EXPECT_THROW(static_cast<void>(control.apply_program(applied)), std::logic_error);
    EXPECT_TRUE(genre.matches(control.program()));
    EXPECT_EQ(control.program().tones, route.tones);
    EXPECT_EQ(control.program().enabled, route.enabled);
    EXPECT_TRUE(control.independent());
    EXPECT_EQ(control.comparison_slot(), 1);
    EXPECT_FALSE(control.workspace().preserve_volume);
    EXPECT_TRUE(control.workspace().match_loudness);
    EXPECT_EQ(control.workspace().modes[mode].versions[0], before.modes[mode].versions[0]);

    for (std::size_t index = 0; index < before.modes.size(); ++index)
        if (index != mode)
            EXPECT_EQ(control.workspace().modes[index], before.modes[index]);

    control.select_channel(0);
    EXPECT_EQ(control.program().bands, other_channel.bands);
    EXPECT_EQ(control.program().count, other_channel.count);
    control.select_channel(1);

    store.fail = false;
    ASSERT_TRUE(control.undo());
    EXPECT_EQ(control.workspace(), before);
    EXPECT_EQ(playback.equalizer_settings(), before.effective_settings());
}

TEST_F(PlaybackPreferencesPolicy, ComparisonEditsAndGroupedDragsHaveOneUndoStep)
{
    app::EqualizerControl control{playback, store};
    control.begin_edit();
    control.set_band_gain(0, 1);
    control.set_band_gain(0, 2);
    control.set_band_gain(0, 3);
    EXPECT_EQ(store.writes, 0U);
    control.finish_edit();
    EXPECT_EQ(store.writes, 1U);
    ASSERT_TRUE(control.undo());
    EXPECT_FLOAT_EQ(control.band_gain(0), 0);
    EXPECT_FALSE(control.can_undo());
    ASSERT_TRUE(control.redo());
    EXPECT_FLOAT_EQ(control.band_gain(0), 3);
    ASSERT_TRUE(control.select_comparison(1));
    EXPECT_FLOAT_EQ(control.band_gain(0), 0);
    control.set_band_gain(0, -4);
    ASSERT_TRUE(control.copy_comparison());
    ASSERT_TRUE(control.select_comparison(0));
    EXPECT_FLOAT_EQ(control.band_gain(0), -4);
    ASSERT_TRUE(control.undo());
    ASSERT_TRUE(control.undo());
    ASSERT_TRUE(control.select_comparison(0));
    EXPECT_FLOAT_EQ(control.band_gain(0), 3);
}

TEST_F(PlaybackPreferencesPolicy, StoredComparisonsRestoreWithoutCreatingHistory)
{
    app::EqualizerControl first{playback, store};
    first.set_band_gain(0, 3);
    ASSERT_TRUE(first.select_comparison(1));
    first.set_band_gain(0, -4);
    auto restored = store.values;
    restored.equalizer_workspace =
        std::make_shared<const app::EqualizerWorkspace>(first.workspace());
    app::EqualizerControl second{playback, store};
    const auto writes = store.writes;
    second.apply_restored(restored);
    EXPECT_FALSE(second.can_undo());
    EXPECT_EQ(second.comparison_slot(), 1U);
    EXPECT_FLOAT_EQ(second.band_gain(0), -4);
    EXPECT_EQ(store.writes, writes);
    ASSERT_TRUE(second.select_comparison(0));
    EXPECT_FLOAT_EQ(second.band_gain(0), 3);
}

TEST_F(PlaybackPreferencesPolicy, TemporaryListeningIsNeverSavedAndCannotOverwriteANewerEdit)
{
    app::EqualizerControl control{playback, store};
    const auto id = control.program().bands[3].id;
    const auto before = control.workspace();
    ASSERT_TRUE(control.audition(id));
    EXPECT_TRUE(control.auditioning());
    EXPECT_EQ(control.workspace(), before);
    EXPECT_EQ(store.writes, 0U);
    control.end_audition();
    EXPECT_FALSE(control.auditioning());
    EXPECT_FALSE(control.audition({99999}));
    ASSERT_TRUE(control.audition(id));
    control.set_band_gain(3, -3);
    EXPECT_FALSE(control.auditioning());
    control.end_audition();
    EXPECT_FLOAT_EQ(control.band_gain(3), -3);
    ASSERT_TRUE(control.audition(id));
    control.select_channel(1);
    EXPECT_FALSE(control.auditioning());
    ASSERT_TRUE(control.audition(id));
    ASSERT_TRUE(control.reset());
    EXPECT_FALSE(control.auditioning());
    playback.stop_accepting();
    EXPECT_FALSE(control.audition(id));
    control.end_audition();
}

TEST_F(PlaybackPreferencesPolicy, UnchangedGesturesNeverPersistOrInvalidateRedo)
{
    app::EqualizerControl control{playback, store};
    control.begin_edit();
    control.finish_edit();
    EXPECT_EQ(store.writes, 0U);
    EXPECT_FALSE(control.can_undo());
    control.set_band_gain(0, 3);
    ASSERT_TRUE(control.undo());
    const auto writes = store.writes;
    control.begin_edit();
    control.set_band_gain(0, 1);
    control.set_band_gain(0, 0);
    control.finish_edit();
    EXPECT_EQ(store.writes, writes);
    EXPECT_TRUE(control.can_redo());
    ASSERT_TRUE(control.redo());
    EXPECT_FLOAT_EQ(control.band_gain(0), 3);
}
