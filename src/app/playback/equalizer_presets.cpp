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
#include <utility>

namespace wiola::app {

namespace {

constexpr GenreEqualizerPreset genre_curve(EqualizerGenre genre, std::array<float, 6> gains)
{
    constexpr std::array frequencies{80., 250., 1000., 3000., 6000., 10000.};
    GenreEqualizerPreset preset{.genre = genre, .bands = {}};
    for (std::size_t index = 0; index < gains.size(); ++index) {
        const auto kind = index == 0    ? audio::FilterKind::low_shelf
            : index == gains.size() - 1 ? audio::FilterKind::high_shelf
                                        : audio::FilterKind::bell;
        preset.bands[index] = {.id = {index + 1},
            .kind = kind,
            .frequency = units::Frequency{frequencies[index]},
            .gain_db = gains[index],
            .quality = .8,
            .channel = std::nullopt};
    }
    return preset;
}

} // namespace

std::span<const GenreEqualizerPreset> genre_equalizer_presets() noexcept
{
    // Broad, restrained listening preferences, not mastering corrections or genre detection.
    static constexpr std::array curves{
        genre_curve(EqualizerGenre::pop, {1.5F, -.5F, 0.F, 1.F, .5F, 1.F}),
        genre_curve(EqualizerGenre::rock, {2.F, -.5F, .5F, 1.5F, -.5F, .5F}),
        genre_curve(EqualizerGenre::metal, {1.5F, -1.F, .5F, 1.F, -1.5F, 0.F}),
        genre_curve(EqualizerGenre::hip_hop, {3.F, .5F, -.5F, 1.F, 0.F, .5F}),
        genre_curve(EqualizerGenre::electronic, {2.5F, -.5F, -.5F, .5F, .5F, 1.5F}),
        genre_curve(EqualizerGenre::dance, {3.F, -1.F, -.5F, 1.F, 1.F, 1.F}),
        genre_curve(EqualizerGenre::jazz, {.5F, .5F, 0.F, .5F, -.5F, .5F}),
        genre_curve(EqualizerGenre::classical, {.5F, 0.F, 0.F, 0.F, .5F, 1.F}),
        genre_curve(EqualizerGenre::acoustic, {0.F, -.5F, .5F, 1.F, 0.F, 1.F}),
        genre_curve(EqualizerGenre::soul, {1.5F, .5F, .5F, .5F, -.5F, 0.F}),
        genre_curve(EqualizerGenre::reggae, {3.F, 1.F, -.5F, 0.F, -.5F, .5F}),
        genre_curve(EqualizerGenre::ambient, {1.F, .5F, -.5F, -.5F, -.5F, 1.F}),
    };
    return curves;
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

bool EqualizerPreset::valid(float gain_limit) const noexcept
{
    const bool named = !name.empty() && name.size() <= 240 &&
        name.find_first_not_of(" \t\r\n") != std::string::npos &&
        std::ranges::none_of(name, [](unsigned char ch) { return ch < 32; });
    return named && program && program->valid(gain_limit) &&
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

bool EqualizerPresets::commit(std::vector<EqualizerPreset> proposed)
{
    if (!store_.write_presets(proposed))
        return false;

    values_.swap(proposed);
    return true;
}

bool EqualizerPresets::save(EqualizerPreset preset)
{
    if (values_.size() == capacity || !preset.valid(gain_limit_) || find(preset.name))
        return false;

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
