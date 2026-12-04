/**
 * @file
 * @brief Off-thread loudness comparison of equalizer versions on the same source.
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

#include "comparison_monitor.hpp"

#include <wiola/audio/equalizer.hpp>
#include <wiola/audio/loudness_meter.hpp>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <utility>

namespace wiola::app {
namespace {

bool same_curves(const EqualizerWorkspace& a, const EqualizerWorkspace& b)
{
    if (a.preserve_volume != b.preserve_volume || a.match_loudness != b.match_loudness)
        return false;
    for (std::size_t mode = 0; mode < a.modes.size(); ++mode)
        for (std::size_t slot = 0; slot < 2; ++slot)
            if (*a.modes[mode].versions[slot] != *b.modes[mode].versions[slot])
                return false;
    return true;
}

struct Reading {
    std::shared_ptr<const EqualizerWorkspace> config;
    std::shared_ptr<audio::SpectrumFeed> feed;
    std::uint64_t epoch{0};
    std::chrono::steady_clock::time_point time;
    ComparisonLevels levels;
};

} // namespace

struct ComparisonMonitor::Impl {
    explicit Impl(core::Lease<audio::SpectrumCapture> input)
        : capture{std::move(input)}
    {
    }

    void run(std::stop_token stop)
    {
        std::shared_ptr<const EqualizerWorkspace> active;
        std::shared_ptr<audio::SpectrumFeed> feed;
        std::uint64_t epoch{0}, sequence{0};
        std::array<std::unique_ptr<audio::LoudnessMeter>, 2> meters;
        std::array<std::unique_ptr<audio::Equalizer>, 2> equalizers;
        audio::SpectrumWindow window;
        std::vector<float> samples;
        std::mutex mutex;
        std::condition_variable_any waiting;
        std::unique_lock lock{mutex};
        while (!stop.stop_requested()) {
            const auto next = config.load(std::memory_order_acquire);
            const auto source = capture->feed();
            if (next && source && source->take_latest(window)) {
                if (!audio::LoudnessMeter::supports(window.spec)) {
                    latest.store(std::make_shared<const Reading>(Reading{next, source, window.epoch,
                                     std::chrono::steady_clock::now(), {.unavailable = true}}),
                        std::memory_order_release);
                    continue;
                }
                const bool changed = next != active || source != feed || epoch != window.epoch;
                const auto delta = window.sequence >= sequence ? window.sequence - sequence : 0;
                const bool gap =
                    delta > audio::SpectrumFeed::window_frames / audio::SpectrumFeed::hop_frames;
                if (changed) {
                    active = next;
                    feed = source;
                    epoch = window.epoch;
                    for (std::size_t slot = 0; slot < 2; ++slot) {
                        meters[slot] = std::make_unique<audio::LoudnessMeter>(window.spec);
                        equalizers[slot] = std::make_unique<audio::Equalizer>(window.spec);
                        auto settings = active->effective_settings();
                        for (std::size_t mode = 0; mode < settings.programs.size(); ++mode)
                            settings.programs[mode] = *active->modes[mode].versions[slot];
                        if (!equalizers[slot]->apply_settings(settings))
                            throw std::invalid_argument{"invalid comparison program"};
                        equalizers[slot]->reset();
                    }
                } else if (gap) {
                    for (std::size_t slot = 0; slot < 2; ++slot) {
                        meters[slot]->reset();
                        equalizers[slot]->reset();
                    }
                }
                const auto fresh = changed || gap ? window.samples.size()
                                                  : static_cast<std::size_t>(delta) *
                        audio::SpectrumFeed::hop_frames * window.spec.num_channels;
                const auto input =
                    std::span{window.samples}.last(std::min(fresh, window.samples.size()));
                std::array<std::optional<double>, 2> loudness;
                for (std::size_t slot = 0; slot < 2; ++slot) {
                    samples.assign(input.begin(), input.end());
                    equalizers[slot]->process(samples);
                    meters[slot]->process(samples);
                    loudness[slot] = meters[slot]->short_term();
                }
                ComparisonLevels levels;
                if (loudness[0] && loudness[1]) {
                    levels.ready = true;
                    const double target = std::min(*loudness[0], *loudness[1]);
                    for (std::size_t slot = 0; slot < 2; ++slot)
                        levels.gains[slot] =
                            static_cast<float>(std::pow(10., (target - *loudness[slot]) / 20));
                }
                if (source->epoch() == epoch && config.load(std::memory_order_acquire) == active)
                    latest.store(std::make_shared<const Reading>(Reading{active, source, epoch,
                                     std::chrono::steady_clock::now(), levels}),
                        std::memory_order_release);
                sequence = window.sequence;
            }
            waiting.wait_for(lock, stop, std::chrono::milliseconds{15}, [] { return false; });
        }
    }

    core::Lease<audio::SpectrumCapture> capture;
    std::atomic<std::shared_ptr<const EqualizerWorkspace>> config;
    std::atomic<std::shared_ptr<const Reading>> latest;
    std::atomic<bool> failed{false};
    std::jthread worker;
};

ComparisonMonitor::ComparisonMonitor(core::Lease<audio::SpectrumCapture> capture)
    : impl_{std::make_unique<Impl>(std::move(capture))}
{
}

ComparisonMonitor::~ComparisonMonitor()
{
    stop();
}

void ComparisonMonitor::stop() noexcept
{
    impl_->capture->set_enabled(false);
    impl_->worker = {};
    impl_->config.store({});
    impl_->latest.store({});
    impl_->failed.store(false);
}

void ComparisonMonitor::configure(const EqualizerWorkspace& workspace)
{
    if (!workspace.valid(audio::EqualizerConfig{}.max_band_gain_db)) {
        stop();
        impl_->failed.store(true);
        return;
    }

    const bool different = std::ranges::any_of(workspace.modes,
        [](const auto& mode) { return *mode.versions[0] != *mode.versions[1]; });
    if (!workspace.match_loudness || !different) {
        stop();
        return;
    }
    const auto old = impl_->config.load();
    if (!old || !same_curves(*old, workspace)) {
        impl_->config.store(std::make_shared<const EqualizerWorkspace>(workspace));
        impl_->latest.store({});
    }
    if (impl_->worker.joinable())
        return;
    impl_->failed.store(false);
    impl_->capture->set_enabled(true);
    try {
        impl_->worker = std::jthread{[this](std::stop_token stop) {
            try {
                impl_->run(stop);
            } catch (...) {
                impl_->failed.store(true);
                impl_->capture->set_enabled(false);
            }
        }};
    } catch (...) {
        impl_->capture->set_enabled(false);
        impl_->failed.store(true);
    }
}

ComparisonLevels ComparisonMonitor::levels() const noexcept
{
    if (impl_->failed.load())
        return {.unavailable = true};
    const auto result = impl_->latest.load(std::memory_order_acquire);
    if (!result || result->config != impl_->config.load() ||
        result->feed != impl_->capture->feed() || result->epoch != result->feed->epoch() ||
        std::chrono::steady_clock::now() - result->time > std::chrono::milliseconds{500})
        return {};
    return result->levels;
}

} // namespace wiola::app
