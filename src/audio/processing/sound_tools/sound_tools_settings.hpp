/**
 * @file
 * @brief Typed listening-effect parameters and observations.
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

#include <wiola/units.hpp>

namespace wiola::audio {

struct DeEsserSettings {
    static constexpr units::Frequency minimum_frequency{2000};
    static constexpr units::Frequency maximum_frequency{12000};
    bool enabled{false};
    float amount{0.5F};
    units::Frequency frequency{6000};
    bool operator==(const DeEsserSettings&) const = default;
};

struct CompressionSettings {
    bool enabled{false};
    float amount{0.35F};
    bool operator==(const CompressionSettings&) const = default;
};

struct RumbleCutSettings {
    static constexpr units::Frequency minimum_frequency{20};
    static constexpr units::Frequency maximum_frequency{160};
    bool enabled{false};
    units::Frequency frequency{40};
    bool operator==(const RumbleCutSettings&) const = default;
};

/// Independent listening effects. Amounts are normalized, and all filters start bypassed.
struct SoundToolsSettings {
    bool enabled{true};
    DeEsserSettings deesser;
    CompressionSettings compression;
    RumbleCutSettings rumble;

    [[nodiscard]] bool valid() const noexcept;

    bool operator==(const SoundToolsSettings&) const = default;
};

struct SoundToolsReadings {
    float deessing_db{0};
    float compression_db{0};
    bool deesser_available{false};
    bool rumble_available{false};
};

} // namespace wiola::audio
