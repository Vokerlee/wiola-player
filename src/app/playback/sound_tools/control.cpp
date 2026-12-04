/**
 * @file
 * @brief Validated listening-filter changes and persistence.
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

#include "sound_tools_control.hpp"

#include <utility>

namespace wiola::app {

SoundToolsControl::SoundToolsControl(core::Lease<audio::SoundTools> processor,
    SoundToolsStore& store)
    : processor_{std::move(processor)}
    , store_{store}
{
    static_cast<void>(processor_->apply(store_.read_sound_tools()));
}

audio::SoundToolsSettings SoundToolsControl::settings() const noexcept
{
    return processor_->settings();
}

audio::SoundToolsReadings SoundToolsControl::readings() noexcept
{
    return processor_->readings();
}

bool SoundToolsControl::apply(const audio::SoundToolsSettings& settings)
{
    if (!processor_->apply(settings))
        return false;

    store_.write_sound_tools(settings);
    return true;
}

bool SoundToolsControl::reset()
{
    return apply({});
}

} // namespace wiola::app
