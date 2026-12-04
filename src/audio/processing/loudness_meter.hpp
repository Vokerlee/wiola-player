/**
 * @file
 * @brief K-weighted short-term loudness measurement.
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

#include <memory>
#include <optional>
#include <span>

namespace wiola::audio {

/// Three-second K-weighted channel energy. Not a gated integrated-programme meter.
/// One analysis owner; configure may allocate, process and reset never allocate.
class LoudnessMeter {
public:
    [[nodiscard]] static bool supports(pcm::StreamSpec spec) noexcept;
    explicit LoudnessMeter(pcm::StreamSpec spec);
    ~LoudnessMeter();
    void reset() noexcept;
    void process(std::span<const float> samples) noexcept;
    [[nodiscard]] std::optional<double> short_term() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace wiola::audio
