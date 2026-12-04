/**
 * @file
 * @brief Lift and cut, one band at a time.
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

#include <wiola/audio/stage.hpp>

#include <cstdint>
#include <memory>

namespace wiola::audio {

struct LevelSnapshot {
    pcm::StreamSpec spec{};
    std::uint64_t epoch{0};
    std::uint64_t sequence{0};
    std::uint64_t frames{0};
    std::uint64_t overloads{0};
    double peak{0};
    double rms{0};
    double held_peak{0};

    [[nodiscard]] static double dbfs(double amplitude) noexcept;
};

/// One rendering producer and one control consumer. Measures whole interleaved frames and
/// never alters PCM. Publication retains short peaks and cumulative overloads between UI polls.
class LevelMeter final : public Stage {
public:
    LevelMeter();
    ~LevelMeter() override;
    [[nodiscard]] LevelSnapshot snapshot() noexcept;
    void process(std::span<float> samples) noexcept override;
    void reset() noexcept override;

private:
    [[nodiscard]] std::unique_ptr<Preparation> prepare_change(pcm::StreamSpec spec) override;
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace wiola::audio
