/**
 * @file
 * @brief Frame-linked sample peak protection.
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

#include <wiola/media/stream_spec.hpp>

#include <cstddef>
#include <span>

namespace wiola::audio {

/// Shared-channel, zero-lookahead protection for double-precision DSP workspaces. Immediate
/// attack prevents sample overload; 100 ms exponential release recovers gain smoothly.
class PeakGuard {
public:
    void configure(pcm::StreamSpec spec) noexcept;
    void reset() noexcept;
    void process(std::span<double> samples) noexcept;
    [[nodiscard]] float reduction_db() const noexcept;

private:
    std::size_t channels_{0};
    double release_{0};
    double gain_{1};
};

} // namespace wiola::audio
