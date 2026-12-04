/**
 * @file
 * @brief Bounded smooth attenuation for measured comparisons.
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

#include <memory>

namespace wiola::audio {

/// Control sets a finite attenuation in [0,1]; rendering ramps over 20 ms, identically for every
/// channel. Stream replacement starts at unity, so a prior track's comparison cannot leak in.
class SmoothedGain final : public Stage {
public:
    SmoothedGain();
    ~SmoothedGain() override;
    [[nodiscard]] bool set_gain(float gain) noexcept;
    [[nodiscard]] float gain() const noexcept;
    void process(std::span<float> samples) noexcept override;
    void reset() noexcept override;

private:
    [[nodiscard]] std::unique_ptr<Preparation> prepare_change(pcm::StreamSpec spec) override;
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace wiola::audio
