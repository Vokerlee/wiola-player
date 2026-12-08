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

#include "media_controls.hpp"

#include <QApplication>
#include <QDebug>
#include <QKeyEvent>
#include <QWidget>

#include <optional>
#include <utility>

namespace wiola::app {
namespace {

std::optional<MediaCommand> command_for(int key)
{
    switch (key) {
    case Qt::Key_MediaPlay:
        return MediaCommand::play;
    case Qt::Key_MediaPause:
        return MediaCommand::pause;
    case Qt::Key_MediaTogglePlayPause:
        return MediaCommand::toggle;
    case Qt::Key_MediaStop:
        return MediaCommand::stop;
    case Qt::Key_MediaNext:
        return MediaCommand::next;
    case Qt::Key_MediaPrevious:
        return MediaCommand::previous;
    default:
        return {};
    }
}

ControlResult apply(PlayerControl& player, MediaCommand command)
{
    switch (command) {
    case MediaCommand::play:
        return player.set_playback(PlaybackIntent::playing);
    case MediaCommand::pause:
        return player.set_playback(PlaybackIntent::paused);
    case MediaCommand::stop:
        return player.set_playback(PlaybackIntent::stopped);
    case MediaCommand::next:
        return player.skip(TrackDirection::next);
    case MediaCommand::previous:
        return player.skip(TrackDirection::previous);
    case MediaCommand::toggle:
        return player.set_playback(player.state().playback.playing ? PlaybackIntent::paused
                                                                   : PlaybackIntent::playing);
    }
    return ControlError::invalid_argument;
}

} // namespace

struct MediaControls::State {
    PlayerControl::Handle player;
    std::shared_ptr<MediaCommandInbox> inbox{std::make_shared<MediaCommandInbox>()};
    std::shared_ptr<SystemMediaSession> session;
    std::optional<MediaSessionState> previous;
    bool closed{};

    void close()
    {
        closed = true;
        inbox->close();
        session.reset();
    }
};

MediaControls::MediaControls(PlayerControl::Handle player, QWidget& window,
    SystemMediaFactory factory)
    : state_{std::make_shared<State>()}
{
    state_->player = std::move(player);
    try {
        state_->session = factory(static_cast<std::uintptr_t>(window.winId()), state_->inbox);
    } catch (const std::exception& error) {
        qWarning() << "System media controls unavailable:" << error.what();
    }
    qApp->installEventFilter(this);
    poll();
}

MediaControls::~MediaControls()
{
    stop();
}

void MediaControls::stop()
{
    state_->close();
}

void MediaControls::poll()
{
    const auto state = state_;
    auto* player = state->player.get();
    if (state->closed)
        return;
    if (!player) {
        state->close();
        return;
    }

    const auto snapshot = player->state();
    const auto status = snapshot.playback.playing                  ? MediaPlayback::playing
        : snapshot.playback.state == engine::PlaybackState::paused ? MediaPlayback::paused
                                                                   : MediaPlayback::stopped;
    const MediaSessionState presentation{snapshot.accepting && snapshot.playback.loaded, status,
        snapshot.playback.track.label()};
    if (const auto session = state->session; session && state->previous != presentation) {
        try {
            session->update(presentation);
            state->previous = presentation;
        } catch (const std::exception& error) {
            qWarning() << "System media controls stopped:" << error.what();
            state->session.reset();
        }
    }

    // Fixed budget: a noisy peripheral cannot monopolize the event loop.
    for (unsigned count = 0; count < 8 && !state->closed; ++count) {
        player = state->player.get();
        if (!player) {
            state->close();
            break;
        }
        const auto command = state->inbox->pop();
        if (!command)
            break;
        static_cast<void>(apply(*player, *command));
        // A native command may retire this adapter. Only owned State survives that callback.
    }
}

bool MediaControls::eventFilter(QObject*, QEvent* event)
{
    const auto state = state_;
    if (state->closed || (state->session && state->session->active()))
        return false;
    if (event->type() != QEvent::KeyPress && event->type() != QEvent::KeyRelease)
        return false;

    const auto* key = static_cast<QKeyEvent*>(event);
    const auto command = command_for(key->key());
    if (!command)
        return false;
    if (event->type() == QEvent::KeyPress && !key->isAutoRepeat())
        static_cast<void>(state->inbox->push(*command));
    event->accept();
    return true;
}

} // namespace wiola::app
