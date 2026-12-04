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

#pragma once

#include <wiola/audio/spectrum_analyzer.hpp>
#include <wiola/audio/spectrum_capture.hpp>
#include <wiola/foundation/lease.hpp>

#include <cstdint>
#include <functional>
#include <memory>

namespace wiola::app {

struct SpectrumSnapshot {
    std::shared_ptr<const audio::Spectrum> before;
    std::shared_ptr<const audio::Spectrum> after;
    std::uint64_t revision{0};
    bool unavailable{false};
    std::uint64_t discontinuity{0};
};

/// Optional analysis worker; retained captures outlive the thread, and stop always joins it.
/// Control owns start/stop. Snapshot reads are safe on any non-rendering consumer thread.
class SpectrumMonitor {
public:
    using Analyze =
        std::move_only_function<audio::Spectrum(pcm::StreamSpec, std::span<const float>)>;

    SpectrumMonitor(core::Lease<audio::SpectrumCapture> before,
        core::Lease<audio::SpectrumCapture> after, Analyze analyze = {});
    ~SpectrumMonitor();
    SpectrumMonitor(const SpectrumMonitor&) = delete;
    SpectrumMonitor& operator=(const SpectrumMonitor&) = delete;

    void set_enabled(bool enabled);
    void set_smoothing(bool enabled) noexcept;
    [[nodiscard]] std::shared_ptr<const SpectrumSnapshot> snapshot() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace wiola::app
