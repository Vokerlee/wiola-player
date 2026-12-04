/**
 * @file
 * @brief The equalizer as the window drives it.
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

#include "spectrum_monitor.hpp"

#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <utility>

namespace wiola::app {

namespace {

struct Analysis {
    std::shared_ptr<audio::SpectrumFeed> feed;
    audio::SpectrumWindow window;
    std::shared_ptr<const audio::Spectrum> spectrum;
    std::uint64_t epoch{0};
    std::uint64_t sequence{0};
    std::uint64_t discontinuity{0};

    bool update(std::shared_ptr<audio::SpectrumFeed> next, auto& analyze, bool smooth)
    {
        bool changed{false};

        if (feed != next || (next && epoch != next->epoch())) {
            feed = std::move(next);
            epoch = feed ? feed->epoch() : 0;
            sequence = 0;
            spectrum.reset();
            ++discontinuity;
            changed = true;
        }

        if (!feed || !feed->take_latest(window))
            return changed;

        auto measured = std::make_shared<audio::Spectrum>(analyze(window.spec, window.samples));

        if (window.epoch != feed->epoch())
            return changed;

        if (smooth && spectrum && spectrum->bins.size() == measured->bins.size()) {
            const double seconds = static_cast<double>((window.sequence - sequence) *
                                       audio::SpectrumFeed::hop_frames) /
                window.spec.sample_rate.hz();
            const double decay = std::exp(-seconds / 0.12);

            for (std::size_t index = 0; index < measured->bins.size(); ++index)
                measured->bins[index].power = decay * spectrum->bins[index].power +
                    (1.0 - decay) * measured->bins[index].power;
        }

        epoch = window.epoch;
        sequence = window.sequence;
        spectrum = std::move(measured);
        return true;
    }
};

} // namespace

struct SpectrumMonitor::Impl {
    Impl(core::Lease<audio::SpectrumCapture> input, core::Lease<audio::SpectrumCapture> output,
        Analyze operation)
        : before{std::move(input)}
        , after{std::move(output)}
        , analyze{std::move(operation)}
    {
    }

    void run(std::stop_token stop)
    {
        audio::SpectrumAnalyzer analyzer{audio::SpectrumFeed::window_frames};
        const auto measure = [&](pcm::StreamSpec spec, std::span<const float> samples) {
            return analyze ? analyze(spec, samples) : analyzer.analyze(spec, samples);
        };
        Analysis input, output;
        std::mutex mutex;
        std::condition_variable_any waiting;
        std::unique_lock lock{mutex};
        std::uint64_t revision{0};

        while (!stop.stop_requested()) {
            const bool input_changed =
                input.update(before->feed(), measure, smoothing.load(std::memory_order_relaxed));
            const bool output_changed =
                output.update(after->feed(), measure, smoothing.load(std::memory_order_relaxed));

            if (input_changed || output_changed)
                latest.store(std::make_shared<const SpectrumSnapshot>(SpectrumSnapshot{
                                 input.spectrum, output.spectrum, ++revision, false,
                                 input.discontinuity}),
                    std::memory_order_release);

            waiting.wait_for(lock, stop, std::chrono::milliseconds{30}, [] { return false; });
        }
    }

    core::Lease<audio::SpectrumCapture> before;
    core::Lease<audio::SpectrumCapture> after;
    Analyze analyze;
    std::atomic<bool> smoothing{true};
    std::atomic<std::shared_ptr<const SpectrumSnapshot>> latest;
    std::shared_ptr<const SpectrumSnapshot> unavailable = [] {
        auto result = std::make_shared<SpectrumSnapshot>();
        result->unavailable = true;
        return result;
    }();
    std::jthread worker;
};

SpectrumMonitor::SpectrumMonitor(core::Lease<audio::SpectrumCapture> before,
    core::Lease<audio::SpectrumCapture> after, Analyze analyze)
    : impl_{std::make_unique<Impl>(std::move(before), std::move(after), std::move(analyze))}
{
}

SpectrumMonitor::~SpectrumMonitor()
{
    set_enabled(false);
}

void SpectrumMonitor::set_enabled(bool enabled)
{
    if (!enabled) {
        impl_->before->set_enabled(false);
        impl_->after->set_enabled(false);
        impl_->worker = {};
        impl_->latest.store({}, std::memory_order_release);
        return;
    }

    if (impl_->worker.joinable())
        return;

    impl_->before->set_enabled(true);
    impl_->after->set_enabled(true);

    try {
        impl_->worker = std::jthread{[this](std::stop_token stop) {
            try {
                impl_->run(stop);
            } catch (...) {
                impl_->before->set_enabled(false);
                impl_->after->set_enabled(false);
                impl_->latest.store(impl_->unavailable, std::memory_order_release);
            }
        }};
    } catch (...) {
        impl_->before->set_enabled(false);
        impl_->after->set_enabled(false);
        impl_->latest.store(impl_->unavailable, std::memory_order_release);
        throw;
    }
}

void SpectrumMonitor::set_smoothing(bool enabled) noexcept
{
    impl_->smoothing.store(enabled, std::memory_order_relaxed);
}

std::shared_ptr<const SpectrumSnapshot> SpectrumMonitor::snapshot() const noexcept
{
    return impl_->latest.load(std::memory_order_acquire);
}

} // namespace wiola::app
