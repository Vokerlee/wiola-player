/**
 * @file
 * @brief Application-owned control facade and owned listener state.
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

#include "control_types.hpp"

#include <wiola/foundation/shared_callback.hpp>
#include <wiola/library/identity.hpp>

#include <span>

namespace wiola::app {

class PlaybackService;
class CatalogControl;

struct QueueVersion {
    std::uint64_t queue{};
    std::size_t structure{}, metadata{};
    bool operator==(const QueueVersion&) const = default;
};

struct QueueCursor {
    QueueVersion version;
    engine::QueueEntryId after;
};

struct QueueTrack {
    engine::QueueEntryId id;
    media::ResourceReference resource;
    std::string title, artist, album;
};

struct QueuePage {
    std::vector<QueueTrack> tracks;
    QueueVersion version;
    std::size_t total{};
    std::optional<engine::QueueEntryId> selected;
    std::optional<engine::PlaybackIdentity> installed;
    bool playing{};
    std::optional<QueueCursor> next;
};

/// Live-queue workflow owned by the nonmoving facade, which enforces owner-thread access.
class QueueControl final {
public:
    static constexpr std::size_t maximum_page_size{128};
    using Persist = core::SharedCallback<ControlDurability()>;
    explicit QueueControl(PlaybackService& playback, Persist persist = {});
    [[nodiscard]] ControlResult replace_saved(const CatalogControl& catalog,
        const library::PlaylistId& playlist, std::optional<library::PlaylistEntryId> selected = {});
    [[nodiscard]] ControlResult play(engine::QueueEntryId occurrence);
    [[nodiscard]] ControlResult clear();
    [[nodiscard]] ControlResult remove(std::span<const engine::QueueEntryId> occurrences);
    [[nodiscard]] ControlResult append(std::vector<media::ResourceReference> resources);
    [[nodiscard]] ControlResult replace(std::vector<media::ResourceReference> resources);
    QueueControl(const QueueControl&) = delete;
    QueueControl& operator=(const QueueControl&) = delete;
    [[nodiscard]] ControlQuery<QueuePage> page(std::size_t limit,
        std::optional<QueueCursor> cursor = {}) const;

private:
    [[nodiscard]] ControlEffect keep(ControlEffect effect);

    PlaybackService& playback_;
    Persist persist_;
    const std::uint64_t identity_;
};

} // namespace wiola::app
