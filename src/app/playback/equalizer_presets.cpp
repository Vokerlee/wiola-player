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

#include "equalizer_presets.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <exception>
#include <random>
#include <utility>

namespace wiola::app {

namespace {

EqualizerPresetId new_preset_id()
{
    std::random_device random;
    static std::atomic<std::uint64_t> next{1};
    auto nonce = next.fetch_add(1, std::memory_order_relaxed);
    constexpr std::string_view digits{"0123456789abcdef"};
    EqualizerPresetId id{"saved:"};
    for (int byte = 0; byte < 16; ++byte) {
        // A per-process nonce also protects deterministic random_device implementations.
        const auto value = random() ^ static_cast<unsigned>(nonce);
        nonce >>= 8;
        id.value += digits[(value >> 4) & 15];
        id.value += digits[value & 15];
    }
    return id;
}

GenreEqualizerPreset genre_curve(EqualizerGenre genre,
    std::array<float, GenreEqualizerPreset::band_count> gains)
{
    const auto ratio = std::cbrt(4.0); // Two thirds of an octave between adjacent centers.
    const audio::BandLayout layout{.first = units::Frequency{25},
        .count = gains.size(),
        .ratio = ratio,
        .quality = std::sqrt(ratio) / (ratio - 1)};
    GenreEqualizerPreset preset{.genre = genre, .bands = {}};
    for (std::size_t index = 0; index < gains.size(); ++index) {
        preset.bands[index] = {.id = {index + 1},
            .frequency = layout.center(index),
            .gain_db = gains[index],
            .quality = layout.quality,
            .channel = std::nullopt};
    }
    return preset;
}

} // namespace

std::span<const GenreEqualizerPreset> genre_equalizer_presets() noexcept
{
    // Listening preferences, not mastering corrections or automatic genre detection.
    static const std::array curves{
        genre_curve(EqualizerGenre::pop,
            {1.00F, 1.25F, 1.50F, 1.25F, 0.50F, -0.50F, -0.50F, -0.25F, 0.00F, 0.25F, 0.75F, 0.75F,
                0.50F, 0.75F, 0.50F}),
        genre_curve(EqualizerGenre::rock,
            {0.50F, 1.00F, 1.50F, 1.50F, 0.75F, -0.50F, -0.50F, 0.00F, 0.50F, 1.00F, 1.25F, 0.75F,
                -0.50F, 0.25F, 0.25F}),
        genre_curve(EqualizerGenre::metal,
            {0.25F, 0.75F, 1.25F, 1.25F, 0.25F, -0.75F, -0.75F, -0.25F, 0.25F, 0.75F, 0.75F, 0.00F,
                -1.00F, -0.25F, 0.00F}),
        genre_curve(EqualizerGenre::hip_hop,
            {1.50F, 2.00F, 2.00F, 1.75F, 1.00F, 0.25F, -0.25F, -0.25F, -0.25F, 0.00F, 0.50F, 0.75F,
                0.25F, 0.25F, 0.00F}),
        genre_curve(EqualizerGenre::electronic,
            {1.25F, 1.75F, 1.75F, 1.25F, 0.50F, -0.50F, -0.50F, -0.50F, -0.25F, 0.00F, 0.50F, 0.50F,
                0.50F, 1.00F, 0.75F}),
        genre_curve(EqualizerGenre::dance,
            {1.25F, 1.75F, 2.00F, 1.75F, 0.50F, -0.75F, -0.75F, -0.50F, -0.25F, 0.25F, 0.75F, 1.00F,
                0.75F, 0.75F, 0.50F}),
        genre_curve(EqualizerGenre::jazz,
            {0.00F, 0.25F, 0.50F, 0.50F, 0.50F, 0.25F, 0.00F, 0.00F, 0.00F, 0.25F, 0.50F, 0.25F,
                -0.25F, 0.25F, 0.25F}),
        genre_curve(EqualizerGenre::classical,
            {0.25F, 0.25F, 0.50F, 0.25F, 0.00F, 0.00F, 0.00F, 0.00F, 0.00F, 0.00F, 0.00F, 0.25F,
                0.25F, 0.50F, 0.75F}),
        genre_curve(EqualizerGenre::acoustic,
            {0.00F, 0.00F, 0.25F, 0.00F, -0.25F, -0.50F, -0.25F, 0.00F, 0.25F, 0.50F, 0.75F, 0.75F,
                0.25F, 0.50F, 0.50F}),
        genre_curve(EqualizerGenre::soul,
            {0.50F, 1.00F, 1.25F, 1.25F, 1.00F, 0.50F, 0.25F, 0.25F, 0.50F, 0.50F, 0.25F, 0.00F,
                -0.50F, -0.25F, 0.00F}),
        genre_curve(EqualizerGenre::reggae,
            {1.00F, 1.50F, 2.00F, 2.00F, 1.50F, 0.75F, 0.25F, -0.25F, -0.50F, -0.25F, 0.00F, 0.00F,
                -0.25F, 0.25F, 0.00F}),
        genre_curve(EqualizerGenre::ambient,
            {0.50F, 0.75F, 1.00F, 1.00F, 0.75F, 0.50F, 0.25F, 0.00F, -0.25F, -0.25F, -0.50F, -0.50F,
                -0.25F, 0.50F, 0.75F}),
    };
    return curves;
}

std::span<const BuiltinEqualizerPreset> builtin_equalizer_presets() noexcept
{
    static const std::array catalog{
        BuiltinEqualizerPreset{{"builtin:flat"},       std::nullopt              },
        BuiltinEqualizerPreset{{"builtin:pop"},        EqualizerGenre::pop       },
        BuiltinEqualizerPreset{{"builtin:rock"},       EqualizerGenre::rock      },
        BuiltinEqualizerPreset{{"builtin:metal"},      EqualizerGenre::metal     },
        BuiltinEqualizerPreset{{"builtin:hip-hop"},    EqualizerGenre::hip_hop   },
        BuiltinEqualizerPreset{{"builtin:electronic"}, EqualizerGenre::electronic},
        BuiltinEqualizerPreset{{"builtin:dance"},      EqualizerGenre::dance     },
        BuiltinEqualizerPreset{{"builtin:jazz"},       EqualizerGenre::jazz      },
        BuiltinEqualizerPreset{{"builtin:classical"},  EqualizerGenre::classical },
        BuiltinEqualizerPreset{{"builtin:acoustic"},   EqualizerGenre::acoustic  },
        BuiltinEqualizerPreset{{"builtin:soul"},       EqualizerGenre::soul      },
        BuiltinEqualizerPreset{{"builtin:reggae"},     EqualizerGenre::reggae    },
        BuiltinEqualizerPreset{{"builtin:ambient"},    EqualizerGenre::ambient   },
    };
    return catalog;
}

const BuiltinEqualizerPreset* builtin_equalizer_preset(const EqualizerPresetId& id) noexcept
{
    const auto catalog = builtin_equalizer_presets();
    const auto found = std::ranges::find(catalog, id, &BuiltinEqualizerPreset::id);
    return found == catalog.end() ? nullptr : &*found;
}

audio::EqualizerProgram GenreEqualizerPreset::apply_to(audio::EqualizerProgram route) const noexcept
{
    route.bands = {};
    std::ranges::copy(bands, route.bands.begin());
    route.count = bands.size();
    return route;
}

bool GenreEqualizerPreset::matches(const audio::EqualizerProgram& route) const noexcept
{
    return std::ranges::equal(route.view(), bands);
}

bool EqualizerPresetId::saved() const noexcept
{
    return value.size() == 38 && value.starts_with("saved:") &&
        std::ranges::all_of(std::string_view{value}.substr(6),
            [](char ch) { return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f'); });
}

bool EqualizerPreset::valid(float gain_limit) const noexcept
{
    const bool named = !name.empty() && name.size() <= 240 &&
        name.find_first_not_of(" \t\r\n") != std::string::npos &&
        std::ranges::none_of(name, [](unsigned char ch) { return ch < 32; });
    return named && (id.value.empty() || id.saved()) && program && program->valid(gain_limit) &&
        (!mode || static_cast<std::size_t>(*mode) < audio::EqualizerSettings::mode_count) &&
        (!program->independent || mode.has_value());
}

bool EqualizerPreset::supports(audio::EqualizerMode current) const noexcept
{
    return !mode || mode == current;
}

EqualizerPresets::EqualizerPresets(EqualizerPresetStore& store, float gain_limit)
    : store_{store}
    , gain_limit_{gain_limit}
{
    auto restored = store_.read_presets(gain_limit_);
    if (restored.size() > capacity)
        return;

    for (const auto& preset : restored) {
        if (!preset.valid(gain_limit_) ||
            std::ranges::count(restored, preset.name, &EqualizerPreset::name) != 1)
            return;
    }

    bool migrated{};
    for (auto& preset : restored) {
        if (preset.id.value.empty()) {
            do {
                preset.id = new_preset_id();
            } while (std::ranges::count(restored, preset.id, &EqualizerPreset::id) != 1);
            migrated = true;
        } else if (std::ranges::count(restored, preset.id, &EqualizerPreset::id) != 1) {
            return;
        }
    }

    // A read-only legacy store must not make its existing sounds disappear.
    if (migrated) {
        try {
            identities_persisted_ = store_.write_presets(restored);
        } catch (const std::exception&) {
            identities_persisted_ = false;
        }
    }
    values_ = std::move(restored);
}

const std::vector<EqualizerPreset>& EqualizerPresets::values() const noexcept
{
    return values_;
}

const EqualizerPreset* EqualizerPresets::find(std::string_view name) const noexcept
{
    const auto found = std::ranges::find(values_, name, &EqualizerPreset::name);
    return found == values_.end() ? nullptr : &*found;
}

const EqualizerPreset* EqualizerPresets::find(const EqualizerPresetId& id) const noexcept
{
    const auto found = std::ranges::find(values_, id, &EqualizerPreset::id);
    return found == values_.end() ? nullptr : &*found;
}

bool EqualizerPresets::rename(const EqualizerPresetId& id, std::string replacement)
{
    const auto* preset = find(id);
    return preset && rename(preset->name, std::move(replacement));
}

bool EqualizerPresets::remove(const EqualizerPresetId& id)
{
    const auto* preset = find(id);
    return preset && remove(preset->name);
}

bool EqualizerPresets::move(const EqualizerPresetId& id, std::size_t position)
{
    const auto* preset = find(id);
    return preset && move(preset->name, position);
}

bool EqualizerPresets::commit(std::vector<EqualizerPreset> proposed)
{
    if (!store_.write_presets(proposed))
        return false;

    values_.swap(proposed);
    identities_persisted_ = true;
    ++revision_;
    return true;
}

bool EqualizerPresets::save(EqualizerPreset preset)
{
    if (values_.size() == capacity || !preset.valid(gain_limit_) || find(preset.name))
        return false;

    const auto imported_id = preset.id;
    do {
        preset.id = new_preset_id();
    } while (preset.id == imported_id ||
        std::ranges::any_of(values_, [&](const auto& value) { return value.id == preset.id; }));
    auto proposed = values_;
    proposed.push_back(std::move(preset));
    return commit(std::move(proposed));
}

bool EqualizerPresets::rename(std::string_view name, std::string replacement)
{
    const auto* original = find(name);
    if (!original || find(replacement))
        return false;

    auto changed = *original;
    changed.name = std::move(replacement);
    if (!changed.valid(gain_limit_))
        return false;

    auto proposed = values_;
    *std::ranges::find(proposed, name, &EqualizerPreset::name) = std::move(changed);
    return commit(std::move(proposed));
}

bool EqualizerPresets::remove(std::string_view name)
{
    if (!find(name))
        return false;

    auto proposed = values_;
    std::erase_if(proposed, [name](const auto& preset) { return preset.name == name; });
    return commit(std::move(proposed));
}

bool EqualizerPresets::move(std::string_view name, std::size_t position)
{
    const auto found = std::ranges::find(values_, name, &EqualizerPreset::name);
    if (found == values_.end() || position >= values_.size())
        return false;

    const auto previous = static_cast<std::size_t>(found - values_.begin());
    if (previous == position)
        return true;

    auto proposed = values_;
    auto moved = std::move(proposed[previous]);
    proposed.erase(proposed.begin() + static_cast<std::ptrdiff_t>(previous));
    proposed.insert(proposed.begin() + static_cast<std::ptrdiff_t>(position), std::move(moved));
    return commit(std::move(proposed));
}

} // namespace wiola::app
