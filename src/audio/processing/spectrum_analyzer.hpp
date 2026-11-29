/**
 * @file
 * @brief One second-order section.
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

#include <complex>
#include <cstddef>
#include <span>
#include <vector>

namespace wiola::audio {

struct SpectrumBin {
    units::Frequency frequency{};
    /// Channel-averaged squared coherent amplitude; 1 is a full-scale bin-centered sine.
    double power{0.0};
    [[nodiscard]] double dbfs(double floor = -120.0) const noexcept;
};

struct Spectrum {
    pcm::StreamSpec spec{};
    std::vector<SpectrumBin> bins;
    std::size_t invalid_samples{0};
};

/// Worker-owned periodic-Hann amplitude spectrum. No Qt, playback or inference dependency.
/// A reusable radix-2 plan restricts sizes to powers of two; input is one complete window.
class SpectrumAnalyzer {
public:
    explicit SpectrumAnalyzer(std::size_t frames);
    [[nodiscard]] Spectrum analyze(pcm::StreamSpec spec, std::span<const float> samples);

    [[nodiscard]] std::size_t frames() const noexcept { return window_.size(); }

private:
    void transform() noexcept;
    std::vector<double> window_;
    std::vector<std::size_t> permutation_;
    std::vector<std::complex<double>> roots_;
    std::vector<std::complex<double>> work_;
    double coherent_sum_{0.0};
};

} // namespace wiola::audio
