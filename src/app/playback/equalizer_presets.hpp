/**
 * @file
 * @brief Named equalizer presets and their persistence port.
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

#include <wiola/audio/equalizer_settings.hpp>

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace wiola::app {

enum class EqualizerGenre {
    pop,
    rock,
    metal,
    hip_hop,
    electronic,
    dance,
    jazz,
    classical,
    acoustic,
    soul,
    reggae,
    ambient,
};

/// Domain identity, independent of translated labels and presentation order.
struct EqualizerPresetId {
    std::string value;
    [[nodiscard]] bool saved() const noexcept;
    [[nodiscard]] bool operator==(const EqualizerPresetId&) const = default;
};

struct BuiltinEqualizerPreset {
    EqualizerPresetId id;
    /// Absence denotes Flat. Custom sound is never an actionable preset.
    std::optional<EqualizerGenre> genre;
};

[[nodiscard]] std::span<const BuiltinEqualizerPreset> builtin_equalizer_presets() noexcept;
[[nodiscard]] const BuiltinEqualizerPreset*
builtin_equalizer_preset(const EqualizerPresetId& id) noexcept;

/// Read-only starting curves. Applying one replaces manual bands in the displayed route only.
struct GenreEqualizerPreset {
    static constexpr std::size_t band_count{15};
    EqualizerGenre genre;
    std::array<audio::EqualizerBand, band_count> bands;

    [[nodiscard]] audio::EqualizerProgram apply_to(audio::EqualizerProgram route) const noexcept;
    [[nodiscard]] bool matches(const audio::EqualizerProgram& route) const noexcept;
};

[[nodiscard]] std::span<const GenreEqualizerPreset> genre_equalizer_presets() noexcept;

struct EqualizerPreset {
    std::string name;
    /// Linked presets are portable across modes; independent routes require their saved mode.
    std::optional<audio::EqualizerMode> mode{};
    std::shared_ptr<const audio::EqualizerProgram> program;
    EqualizerPresetId id{};

    [[nodiscard]] bool valid(float gain_limit) const noexcept;
    [[nodiscard]] bool supports(audio::EqualizerMode current) const noexcept;
};

class EqualizerPresetStore {
public:
    virtual ~EqualizerPresetStore() = default;
    [[nodiscard]] virtual std::vector<EqualizerPreset> read_presets(float gain_limit) const = 0;
    [[nodiscard]] virtual bool write_presets(const std::vector<EqualizerPreset>& presets) = 0;
};

/// User library is separate from the working EQ: reset and undo never remove saved presets.
class EqualizerPresets {
public:
    static constexpr std::size_t capacity{128};
    EqualizerPresets(EqualizerPresetStore& store, float gain_limit);
    [[nodiscard]] const std::vector<EqualizerPreset>& values() const noexcept;
    [[nodiscard]] const EqualizerPreset* find(std::string_view name) const noexcept;
    /// Save always creates a new library identity, including copies and imported files.
    [[nodiscard]] const EqualizerPreset* find(const EqualizerPresetId& id) const noexcept;
    [[nodiscard]] bool rename(const EqualizerPresetId& id, std::string replacement);
    [[nodiscard]] bool remove(const EqualizerPresetId& id);
    [[nodiscard]] bool move(const EqualizerPresetId& id, std::size_t position);
    [[nodiscard]] bool save(EqualizerPreset preset);

    [[nodiscard]] bool identities_persisted() const noexcept { return identities_persisted_; }

    [[nodiscard]] std::uint64_t revision() const noexcept { return revision_; }

    [[nodiscard]] bool rename(std::string_view name, std::string replacement);
    [[nodiscard]] bool remove(std::string_view name);
    /// Move to a final zero-based library position; persistence failure retains the old order.
    [[nodiscard]] bool move(std::string_view name, std::size_t position);

private:
    [[nodiscard]] bool commit(std::vector<EqualizerPreset> proposed);

    EqualizerPresetStore& store_;
    float gain_limit_;
    std::vector<EqualizerPreset> values_;
    bool identities_persisted_{true};
    std::uint64_t revision_{};
};

} // namespace wiola::app
