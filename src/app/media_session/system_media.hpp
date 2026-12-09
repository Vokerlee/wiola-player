/**
 * @file
 * @brief Operating system media-session integration.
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

#include <wiola/app/media_session/media_session_export.hpp>
#include <wiola/foundation/bounded_queue.hpp>

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>

namespace wiola::app {

enum class MediaCommand {
    play,
    pause,
    toggle,
    stop,
    next,
    previous,
};

/// The OS callback owns this inbox, never a player or a window reference.
class MediaCommandInbox final {
public:
    [[nodiscard]] bool push(MediaCommand command) noexcept
    {
        const std::lock_guard lock{mutex_};
        return !closed_ && queue_.try_push(std::move(command));
    }

    [[nodiscard]] std::optional<MediaCommand> pop() noexcept
    {
        const std::lock_guard lock{mutex_};
        return queue_.try_pop();
    }

    void close() noexcept
    {
        const std::lock_guard lock{mutex_};
        closed_ = true;
        queue_.clear();
    }

private:
    std::mutex mutex_;
    core::BoundedQueue<MediaCommand, 32> queue_;
    bool closed_{};
};

enum class MediaPlayback {
    stopped,
    playing,
    paused,
};

struct MediaSessionState {
    bool enabled{};
    MediaPlayback playback{MediaPlayback::stopped};
    std::string title;
    bool operator==(const MediaSessionState&) const = default;
};

/// Platform driver owns registration/revocation; update is called only on the UI owner thread.
class SystemMediaSession {
public:
    virtual ~SystemMediaSession() = default;
    [[nodiscard]] virtual bool active() const noexcept = 0;
    virtual void update(const MediaSessionState& state) = 0;
};

using SystemMediaFactory = std::function<std::unique_ptr<SystemMediaSession>(std::uintptr_t,
    std::shared_ptr<MediaCommandInbox>)>;

[[nodiscard]] WIOLA_MEDIA_SESSION_EXPORT std::unique_ptr<SystemMediaSession>
make_system_media_session(std::uintptr_t window, std::shared_ptr<MediaCommandInbox> inbox);

} // namespace wiola::app
