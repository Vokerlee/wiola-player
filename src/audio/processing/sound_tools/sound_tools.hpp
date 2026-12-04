/**
 * @file
 * @brief Independent real-time listening effects.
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

#include "sound_tools_settings.hpp"

#include <wiola/audio/stage.hpp>

#include <memory>
#include <span>

namespace wiola::audio {

/// Zero-lookahead, linked-channel listening effects, independent of EQ bands and frontends.
/// Settings/readings have one control-thread owner; process has one render-thread owner.
class SoundTools final : public Stage {
public:
    SoundTools();
    ~SoundTools() override;

    [[nodiscard]] bool apply(const SoundToolsSettings& settings) noexcept;
    [[nodiscard]] SoundToolsSettings settings() const noexcept;
    [[nodiscard]] SoundToolsReadings readings() noexcept;

    void process(std::span<float> samples) noexcept override;
    void reset() noexcept override;

private:
    std::unique_ptr<Preparation> prepare_change(pcm::StreamSpec spec) override;
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace wiola::audio
