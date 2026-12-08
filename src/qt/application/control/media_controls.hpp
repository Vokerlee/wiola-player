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

#include "system_media.hpp"

#include <wiola/app/control/player_control.hpp>

#include <QObject>

#include <functional>
#include <memory>

class QWidget;

namespace wiola::app {

using SystemMediaFactory = std::function<std::unique_ptr<SystemMediaSession>(std::uintptr_t,
    std::shared_ptr<MediaCommandInbox>)>;

/// Adapts OS media commands and foreground media keys to the native control facade.
class MediaControls final : public QObject {
public:
    MediaControls(PlayerControl::Handle player, QWidget& window,
        SystemMediaFactory factory = make_system_media_session);
    ~MediaControls() override;
    void poll();
    void stop();

protected:
    bool eventFilter(QObject* object, QEvent* event) override;

private:
    struct State;
    std::shared_ptr<State> state_;
};

} // namespace wiola::app
