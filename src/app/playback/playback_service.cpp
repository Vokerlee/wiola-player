/**
 * @file
 * @brief Small application facade over playback, queue, loading, and audio values.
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

#include "playback_service.hpp"

#include <wiola/audio/equalizer.hpp>
#include <wiola/audio/processing_chain.hpp>
#include <wiola/audio/smoothed_gain.hpp>
#include <wiola/audio/volume.hpp>

#include <cmath>
#include <initializer_list>
#include <memory>
#include <stdexcept>
#include <utility>

namespace wiola::app {

struct PlaybackService::Impl {
    Impl(engine::OutputFactory output, std::shared_ptr<media::MediaProvider> provider,
        SpectrumMonitor::Analyze analyze)
        : session{processing, std::move(output), std::move(provider)}
        , spectrum{before, after, std::move(analyze)}
        , comparison{comparison_input}
    {
    }

    core::Lease<audio::LevelMeter> input_level = core::Lease<audio::LevelMeter>::make();
    core::Lease<audio::LevelMeter> output_level = core::Lease<audio::LevelMeter>::make();
    core::Lease<audio::SpectrumCapture> comparison_input =
        core::Lease<audio::SpectrumCapture>::make();
    core::Lease<audio::SmoothedGain> comparison_gain = core::Lease<audio::SmoothedGain>::make();
    core::Lease<audio::SpectrumCapture> before = core::Lease<audio::SpectrumCapture>::make();
    core::Lease<audio::SpectrumCapture> after = core::Lease<audio::SpectrumCapture>::make();
    core::Lease<audio::Equalizer> equalizer =
        core::Lease<audio::Equalizer>::make(pcm::StreamSpec{});
    core::Lease<audio::SoundTools> sound_tools = core::Lease<audio::SoundTools>::make();
    core::Lease<audio::Volume> volume = core::Lease<audio::Volume>::make();
    core::Lease<audio::ProcessingChain> processing = core::Lease<audio::ProcessingChain>::make(
        std::initializer_list<core::Lease<audio::Stage>>{input_level, sound_tools, comparison_input,
            before, equalizer, comparison_gain, after, volume, output_level}
    );
    engine::Session session;
    SpectrumMonitor spectrum;
    ComparisonMonitor comparison;
    std::optional<EqualizerWorkspace> workspace;

    void refresh_comparison() noexcept
    {
        const auto levels = comparison.levels();
        const auto mode = static_cast<std::size_t>(audio::equalizer_mode(equalizer->stream_spec()));
        const float gain =
            workspace && workspace->match_loudness && levels.ready && !equalizer->previewing()
            ? levels.gains[workspace->modes[mode].active]
            : 1;
        static_cast<void>(comparison_gain->set_gain(gain));
    }

    bool accepting{true};
};

PlaybackService::PlaybackService(engine::OutputFactory output,
    std::shared_ptr<media::MediaProvider> provider, SpectrumMonitor::Analyze analyze)
{
    if (!output)
        throw std::invalid_argument{"playback application requires an output factory"};
    impl_ = std::make_unique<Impl>(std::move(output), std::move(provider), std::move(analyze));
}

PlaybackService::~PlaybackService() = default;

core::Lease<audio::SoundTools> PlaybackService::sound_tools() const noexcept
{
    return impl_->sound_tools;
}

bool PlaybackService::accepting() const noexcept
{
    return impl_->accepting;
}

void PlaybackService::stop_accepting() noexcept
{
    impl_->accepting = false;
    impl_->spectrum.set_enabled(false);
    impl_->comparison.stop();
    impl_->session.stop();
}

engine::OperationReceipt PlaybackService::open(std::vector<media::ResourceReference> tracks)
{
    if (!impl_->accepting)
        return {.id = 0,
            .operation = engine::OperationKind::open,
            .acceptance = engine::CommandResult::unavailable};

    impl_->session.open(std::move(tracks));

    return {.id = impl_->session.open_request_id(),
        .operation = engine::OperationKind::open,
        .acceptance = engine::CommandResult::accepted};
}

engine::OperationReceipt PlaybackService::open_request() const noexcept
{
    const auto id = impl_->session.open_request_id();
    return {.id = id,
        .operation = engine::OperationKind::open,
        .acceptance = id ? engine::CommandResult::accepted : engine::CommandResult::unavailable};
}

void PlaybackService::add(std::vector<media::ResourceReference> tracks)
{
    if (!impl_->accepting)
        return;
    impl_->session.add(std::move(tracks));
}

bool PlaybackService::remove(std::size_t index)
{
    if (!impl_->accepting)
        return false;
    return impl_->session.remove(index);
}

void PlaybackService::clear()
{
    if (!impl_->accepting)
        return;
    impl_->session.clear();
}

bool PlaybackService::play_track(std::size_t index)
{
    if (!impl_->accepting)
        return false;
    return impl_->session.play_track(index);
}

bool PlaybackService::next_track()
{
    if (!impl_->accepting)
        return false;
    return impl_->session.next_track();
}

bool PlaybackService::previous_track()
{
    if (!impl_->accepting)
        return false;
    return impl_->session.previous_track();
}

engine::CommandResult PlaybackService::play() noexcept
{
    if (!impl_->accepting)
        return engine::CommandResult::unavailable;
    return impl_->session.play() ? engine::CommandResult::accepted
                                 : engine::CommandResult::unavailable;
}

engine::CommandResult PlaybackService::pause() noexcept
{
    if (!impl_->accepting)
        return engine::CommandResult::unavailable;
    return impl_->session.pause() ? engine::CommandResult::accepted
                                  : engine::CommandResult::unavailable;
}

engine::CommandResult PlaybackService::resume() noexcept
{
    if (!impl_->accepting)
        return engine::CommandResult::unavailable;
    return impl_->session.resume() ? engine::CommandResult::accepted
                                   : engine::CommandResult::unavailable;
}

std::optional<engine::Session::MediaReplacementState>
PlaybackService::release_media(const media::ResourceReference& resource)
{
    return impl_->session.release_media(resource);
}

void PlaybackService::restore_media(const engine::Session::MediaReplacementState& state)
{
    if (impl_->accepting)
        static_cast<void>(impl_->session.restore_media(state));
}

void PlaybackService::stop() noexcept
{
    impl_->session.stop();
}

void PlaybackService::seek(units::Time position) noexcept
{
    if (!impl_->accepting)
        return;
    impl_->session.seek(position);
}

void PlaybackService::set_volume(float gain) noexcept
{
    if (!impl_->accepting)
        return;
    impl_->volume->set_gain(gain);
}

float PlaybackService::volume() const noexcept
{
    return impl_->volume->gain();
}

void PlaybackService::set_equalizer_enabled(bool enabled) noexcept
{
    if (!impl_->accepting)
        return;
    impl_->equalizer->set_enabled(enabled);
}

bool PlaybackService::equalizer_enabled() const noexcept
{
    return impl_->equalizer->enabled();
}

void PlaybackService::set_equalizer_band(std::size_t index, float db) noexcept
{
    if (!impl_->accepting)
        return;
    impl_->equalizer->set_band_gain(index, db);
}

float PlaybackService::equalizer_band(std::size_t index) const noexcept
{
    return impl_->equalizer->band_gain(index);
}

std::size_t PlaybackService::num_equalizer_bands() const noexcept
{
    return impl_->equalizer->num_bands();
}

const audio::VolumePolicy& PlaybackService::volume_policy() const noexcept
{
    return impl_->volume->policy();
}

const audio::EqualizerConfig& PlaybackService::equalizer_config() const noexcept
{
    return impl_->equalizer->config();
}

void PlaybackService::configure_comparison(const EqualizerWorkspace& workspace)
{
    impl_->workspace = workspace;
    impl_->comparison.configure(workspace);
    impl_->refresh_comparison();
}

EqualizerReadings PlaybackService::equalizer_readings() noexcept
{
    return {impl_->input_level->snapshot(), impl_->output_level->snapshot(),
        impl_->equalizer->reduction_db(), impl_->comparison_gain->gain(),
        impl_->comparison.levels()};
}

float PlaybackService::equalizer_preamp() const noexcept
{
    return impl_->equalizer->preamp();
}

units::Frequency PlaybackService::equalizer_band_center(std::size_t index) const noexcept
{
    return impl_->equalizer->band_center(index);
}

audio::EqualizerSettings PlaybackService::equalizer_settings() const noexcept
{
    return impl_->equalizer->settings();
}

bool PlaybackService::apply_equalizer_settings(const audio::EqualizerSettings& settings) noexcept
{
    return impl_->accepting && impl_->equalizer->apply_settings(settings);
}

audio::EqualizerProgram PlaybackService::equalizer_program() const noexcept
{
    return impl_->equalizer->program();
}

bool PlaybackService::apply_equalizer_program(const audio::EqualizerProgram& program) noexcept
{
    return impl_->accepting && impl_->equalizer->apply_program(program);
}

bool PlaybackService::preview_equalizer_program(const audio::EqualizerProgram& program) noexcept
{
    const bool accepted = impl_->accepting && impl_->equalizer->preview_program(program);
    if (accepted)
        static_cast<void>(impl_->comparison_gain->set_gain(1));
    return accepted;
}

void PlaybackService::cancel_equalizer_preview() noexcept
{
    impl_->equalizer->cancel_preview();
    impl_->refresh_comparison();
}

bool PlaybackService::equalizer_previewing() const noexcept
{
    return impl_->equalizer->previewing();
}

bool PlaybackService::equalizer_band_active(std::size_t index) const noexcept
{
    return impl_->equalizer->band_active(index);
}

pcm::StreamSpec PlaybackService::equalizer_stream_spec() const noexcept
{
    return impl_->equalizer->stream_spec();
}

std::optional<double>
PlaybackService::equalizer_response_db(units::Frequency frequency) const noexcept
{
    return equalizer_response_db(frequency, 0);
}

std::optional<double> PlaybackService::equalizer_response_db(units::Frequency frequency,
    std::size_t channel) const noexcept
{
    auto response = impl_->equalizer->response_db(frequency, channel);
    if (response)
        *response += 20 * std::log10(std::max(impl_->comparison_gain->gain(), 1e-12F));
    return response;
}

void PlaybackService::set_spectrum_smoothing(bool enabled) noexcept
{
    impl_->spectrum.set_smoothing(enabled);
}

bool PlaybackService::set_spectrum_enabled(bool enabled) noexcept
{
    if (enabled && !impl_->accepting)
        return false;

    try {
        impl_->spectrum.set_enabled(enabled);
        return true;
    } catch (...) {
        return false;
    }
}

std::shared_ptr<const SpectrumSnapshot> PlaybackService::spectrum() const noexcept
{
    return impl_->spectrum.snapshot();
}

engine::CommandResult PlaybackService::toggle_playback() noexcept
{
    switch (state()) {
    case engine::PlaybackState::playing:
        return pause();
    case engine::PlaybackState::paused:
        return resume();
    default:
        return play();
    }
}

void PlaybackService::seek_to(double fraction) noexcept
{
    if (const auto duration{total_time()})
        seek(*duration * fraction);
}

void PlaybackService::cycle_repeat() noexcept
{
    using Repeat = engine::RepeatMode;
    switch (repeat()) {
    case Repeat::none:
        set_repeat(Repeat::all);
        break;
    case Repeat::all:
        set_repeat(Repeat::track);
        break;
    case Repeat::track:
        set_repeat(Repeat::none);
        break;
    }
}

PlayerPresentation present_playback(const PlaybackService& service)
{
    return {.playback = service.snapshot(),
        .repeat = service.repeat(),
        .shuffled = service.shuffled()};
}

engine::PlaybackSnapshot PlaybackService::pump()
{
    impl_->session.catch_up();
    impl_->refresh_comparison();
    return impl_->session.snapshot();
}

engine::OperationOutcomes PlaybackService::take_outcomes()
{
    return impl_->session.take_outcomes();
}

std::optional<engine::OperationId> PlaybackService::pending_open() const noexcept
{
    return impl_->session.pending_open();
}

engine::PlaybackSnapshot PlaybackService::snapshot() const
{
    return impl_->session.snapshot();
}

bool PlaybackService::reading() const noexcept
{
    return impl_->session.reading();
}

bool PlaybackService::loaded() const noexcept
{
    return impl_->session.loaded();
}

bool PlaybackService::playing() const noexcept
{
    return impl_->session.playing();
}

engine::OpenResult PlaybackService::open_result() const noexcept
{
    return impl_->session.open_result();
}

engine::PlaybackState PlaybackService::state() const noexcept
{
    return impl_->session.state();
}

units::Time PlaybackService::time_played() const noexcept
{
    return impl_->session.time_played();
}

std::optional<units::Time> PlaybackService::total_time() const noexcept
{
    return impl_->session.total_time();
}

bool PlaybackService::seekable() const noexcept
{
    return impl_->session.seekable();
}

std::vector<std::string> PlaybackService::playback_extensions() const
{
    return impl_->session.playback_extensions();
}

const engine::QueueView& PlaybackService::playlist() const noexcept
{
    return impl_->session.playlist();
}

const media::ResourceReference& PlaybackService::track() const noexcept
{
    return impl_->session.track();
}

void PlaybackService::set_repeat(engine::RepeatMode repeat) noexcept
{
    if (!impl_->accepting)
        return;
    impl_->session.set_repeat(repeat);
}

engine::RepeatMode PlaybackService::repeat() const noexcept
{
    return impl_->session.repeat();
}

void PlaybackService::shuffle(bool on)
{
    if (!impl_->accepting)
        return;
    impl_->session.shuffle(on);
}

bool PlaybackService::shuffled() const noexcept
{
    return impl_->session.shuffled();
}

} // namespace wiola::app
