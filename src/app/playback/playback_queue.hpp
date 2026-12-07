/**
 * @file
 * @brief Explicit saved-document commands for the real playback queue.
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

#include "playback_service.hpp"

#include <wiola/library/repository.hpp>

#include <functional>

namespace wiola::app {

struct PlaybackQueueResult {
    engine::OpenResult open_result{engine::OpenResult::unsupported};
    std::size_t queued{0};
    std::size_t unavailable{0};
    bool requested{false};
    engine::OperationReceipt receipt{};
};

class PlaybackQueue final {
public:
    using Resolve =
        std::function<std::optional<media::ResourceReference>(const library::TrackRecord&)>;

    [[nodiscard]] PlaybackQueueResult replace_with_resources(PlaybackService& session,
        std::vector<media::ResourceReference> tracks) const;
    [[nodiscard]] PlaybackQueueResult append_resources(PlaybackService& session,
        std::vector<media::ResourceReference> tracks) const;
    [[nodiscard]] PlaybackQueueResult replace_with_saved_playlist(PlaybackService& session,
        const library::LibraryRepository& repository, const library::PlaylistId& id,
        Resolve resolve, std::optional<library::PlaylistEntryId> selected = {}) const;
};

} // namespace wiola::app
