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

#pragma once

#include "equalizer_workspace.hpp"

#include <wiola/audio/spectrum_capture.hpp>
#include <wiola/foundation/lease.hpp>

#include <array>
#include <chrono>
#include <memory>

namespace wiola::app {

struct ComparisonLevels {
    std::array<float, 2> gains{1, 1};
    bool ready{false};
    bool unavailable{false};
};

/// Measures both programs on the same captured PCM, outside the rendering thread.
/// Control owns configure/levels; stop joins before retained capture destruction.
class ComparisonMonitor {
public:
    explicit ComparisonMonitor(core::Lease<audio::SpectrumCapture> capture);
    ~ComparisonMonitor();
    void configure(const EqualizerWorkspace& workspace);
    void stop() noexcept;
    [[nodiscard]] ComparisonLevels levels() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace wiola::app
