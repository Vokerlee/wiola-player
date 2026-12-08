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

#include <app/control/tests/support.hpp>
#include <qt/application/control/media_controls.hpp>

#include <QApplication>
#include <QKeyEvent>
#include <QWidget>

#include <array>
#include <thread>

namespace {

using namespace wiola;
using namespace wiola::app;
using namespace wiola::app::test;

struct DriverState {
    std::shared_ptr<MediaCommandInbox> inbox;
    std::vector<MediaSessionState> updates;
    bool active{};
    bool fail{};
    bool retired{};
    std::function<void()> updating;
};

class FakeSession final : public SystemMediaSession {
public:
    explicit FakeSession(std::shared_ptr<DriverState> state)
        : state_{std::move(state)}
    {
    }

    ~FakeSession() override { state_->retired = true; }

    bool active() const noexcept override { return state_->active; }

    void update(const MediaSessionState& state) override
    {
        if (state_->fail)
            throw std::runtime_error{"driver unavailable"};
        state_->updates.push_back(state);
        if (state_->updating)
            state_->updating();
    }

private:
    std::shared_ptr<DriverState> state_;
};

SystemMediaFactory fake_factory(std::shared_ptr<DriverState> state)
{
    return [state](std::uintptr_t window, std::shared_ptr<MediaCommandInbox> inbox) {
        EXPECT_NE(window, 0);
        state->inbox = std::move(inbox);
        return std::make_unique<FakeSession>(state);
    };
}

void key(QWidget& window, int value, bool repeat = false, QEvent::Type type = QEvent::KeyPress)
{
    QKeyEvent event{type, value, Qt::NoModifier, {}, repeat};
    QApplication::sendEvent(&window, &event);
}

TEST(MediaInbox, BoundedHandoffRetainsOrderAndRejectsLateCallbacks)
{
    auto inbox = std::make_shared<MediaCommandInbox>();
    std::jthread producer{[inbox] {
        for (unsigned index = 0; index < 32; ++index)
            EXPECT_TRUE(inbox->push(index % 2 ? MediaCommand::previous : MediaCommand::next));
        EXPECT_FALSE(inbox->push(MediaCommand::stop));
    }};
    producer.join();

    for (unsigned index = 0; index < 32; ++index)
        EXPECT_EQ(inbox->pop(), index % 2 ? MediaCommand::previous : MediaCommand::next);
    EXPECT_FALSE(inbox->pop());

    EXPECT_TRUE(inbox->push(MediaCommand::play));
    inbox->close();
    EXPECT_FALSE(inbox->pop());
    EXPECT_FALSE(inbox->push(MediaCommand::pause));
}

TEST_F(PlayerControlTest, MediaKeysExecuteOnTheOwnerPumpAndIgnoreRepeatAndRelease)
{
    ASSERT_TRUE(load(playback));
    PlayerControl control{playback, volume};
    static_cast<void>(control.set_playback(PlaybackIntent::playing));
    QWidget window;
    MediaControls media{control.handle(), window,
        [](auto, auto) { return std::unique_ptr<SystemMediaSession>{}; }};

    key(window, Qt::Key_MediaPause);
    EXPECT_TRUE(playback.playing());
    media.poll();
    EXPECT_FALSE(playback.playing());

    key(window, Qt::Key_MediaPlay);
    media.poll();
    EXPECT_TRUE(playback.playing());

    key(window, Qt::Key_MediaTogglePlayPause, true);
    key(window, Qt::Key_MediaTogglePlayPause, false, QEvent::KeyRelease);
    key(window, Qt::Key_A);
    media.poll();
    EXPECT_TRUE(playback.playing());

    key(window, Qt::Key_MediaTogglePlayPause);
    media.poll();
    EXPECT_FALSE(playback.playing());
    key(window, Qt::Key_MediaTogglePlayPause);
    media.poll();
    EXPECT_TRUE(playback.playing());

    key(window, Qt::Key_MediaStop);
    media.poll();
    EXPECT_EQ(playback.state(), engine::PlaybackState::stopped);
}

TEST_F(PlayerControlTest, PlatformSessionUsesInstalledStateAndDoesNotDoubleHandleQtKeys)
{
    ASSERT_TRUE(load(playback));
    PlayerControl control{playback, volume};
    static_cast<void>(control.set_playback(PlaybackIntent::playing));
    auto driver = std::make_shared<DriverState>();
    driver->active = true;
    QWidget window;
    MediaControls media{control.handle(), window, fake_factory(driver)};
    ASSERT_EQ(driver->updates.size(), 1);
    EXPECT_EQ(driver->updates.front(), (MediaSessionState{true, MediaPlayback::playing, "Track"}));

    media.poll();
    EXPECT_EQ(driver->updates.size(), 1);
    key(window, Qt::Key_MediaPause);
    media.poll();
    EXPECT_TRUE(playback.playing());

    std::jthread callback{[driver] { EXPECT_TRUE(driver->inbox->push(MediaCommand::pause)); }};
    callback.join();
    media.poll();
    EXPECT_FALSE(playback.playing());
    media.poll();
    ASSERT_EQ(driver->updates.size(), 2);
    EXPECT_EQ(driver->updates.back().playback, MediaPlayback::paused);

    media.stop();
    EXPECT_TRUE(driver->retired);
    EXPECT_FALSE(driver->inbox->push(MediaCommand::next));
    key(window, Qt::Key_MediaPlay);
    media.poll();
    EXPECT_FALSE(playback.playing());
}

TEST_F(PlayerControlTest, PlatformCommandsUseTheExistingTrackNavigation)
{
    static_cast<void>(playback.open({
        {"test", "first",  "First" },
        {"test", "second", "Second"}
    }));
    ASSERT_TRUE(complete_load(playback));
    PlayerControl control{playback, volume};
    static_cast<void>(control.set_playback(PlaybackIntent::playing));
    auto driver = std::make_shared<DriverState>();
    QWidget window;
    MediaControls media{control.handle(), window, fake_factory(driver)};

    key(window, Qt::Key_MediaNext);
    media.poll();
    ASSERT_TRUE(complete_load(playback));
    EXPECT_EQ(control.state().playback.track.label(), "Second");

    key(window, Qt::Key_MediaPrevious);
    media.poll();
    ASSERT_TRUE(complete_load(playback));
    EXPECT_EQ(control.state().playback.track.label(), "First");
}

TEST_F(PlayerControlTest, DriverFailureFallsBackWithoutInterruptingPlayback)
{
    ASSERT_TRUE(load(playback));
    PlayerControl control{playback, volume};
    static_cast<void>(control.set_playback(PlaybackIntent::playing));
    QWidget window;
    {
        MediaControls media{control.handle(), window,
            [](auto, auto) -> std::unique_ptr<SystemMediaSession> {
                throw std::runtime_error{"no session service"};
            }};
        key(window, Qt::Key_MediaPause);
        media.poll();
        EXPECT_FALSE(playback.playing());
    }

    auto driver = std::make_shared<DriverState>();
    driver->fail = true;
    MediaControls media{control.handle(), window, fake_factory(driver)};
    EXPECT_TRUE(driver->retired);
    key(window, Qt::Key_MediaPlay);
    media.poll();
    EXPECT_TRUE(playback.playing());
}

TEST_F(PlayerControlTest, OwnerExpirationAndBoundedBatchesAreSafe)
{
    ASSERT_TRUE(load(playback));
    auto control = std::make_unique<PlayerControl>(playback, volume);
    static_cast<void>(control->set_playback(PlaybackIntent::playing));
    auto driver = std::make_shared<DriverState>();
    QWidget window;
    MediaControls media{control->handle(), window, fake_factory(driver)};
    for (unsigned index = 0; index < 10; ++index)
        ASSERT_TRUE(driver->inbox->push(MediaCommand::toggle));
    media.poll();
    EXPECT_TRUE(playback.playing());
    EXPECT_EQ(driver->inbox->pop(), MediaCommand::toggle);
    media.poll();
    EXPECT_FALSE(playback.playing());

    ASSERT_TRUE(driver->inbox->push(static_cast<MediaCommand>(255)));
    media.poll();
    EXPECT_FALSE(playback.playing());

    control.reset();
    ASSERT_TRUE(driver->inbox->push(MediaCommand::play));
    media.poll();
    EXPECT_TRUE(driver->retired);
    EXPECT_FALSE(playback.playing());
}

TEST_F(PlayerControlTest, RetiringTheOwnerDuringPlatformPublicationClosesAdmission)
{
    ASSERT_TRUE(load(playback));
    auto control = std::make_unique<PlayerControl>(playback, volume);
    auto driver = std::make_shared<DriverState>();
    QWidget window;
    MediaControls media{control->handle(), window, fake_factory(driver)};
    driver->updating = [&] {
        control.reset();
    };
    static_cast<void>(control->set_playback(PlaybackIntent::playing));

    media.poll();
    EXPECT_FALSE(control);
    EXPECT_TRUE(driver->retired);
    EXPECT_FALSE(driver->inbox->push(MediaCommand::pause));
}

#ifndef _WIN32
TEST(SystemMediaFallback, LeavesBackgroundRoutingToTheOperatingSystem)
{
    EXPECT_FALSE(make_system_media_session(0, std::make_shared<MediaCommandInbox>()));
}
#endif

#ifdef _WIN32
TEST(SystemMediaWindows, RegistersTheNativeWindowAndPublishesPlaybackWithoutAnAudioDriver)
{
    QWidget window;
    window.show();
    const auto inbox = std::make_shared<MediaCommandInbox>();
    auto session = make_system_media_session(static_cast<std::uintptr_t>(window.winId()), inbox);
    ASSERT_NE(session, nullptr);
    EXPECT_FALSE(session->active());

    session->update({true, MediaPlayback::playing, "Русское название"});
    EXPECT_TRUE(session->active());
    session->update({true, MediaPlayback::paused, "Paused track"});
    EXPECT_TRUE(session->active());
    session->update({false, MediaPlayback::stopped, {}});
    EXPECT_FALSE(session->active());

    inbox->close();
    session.reset();
}
#endif

} // namespace

int main(int argc, char** argv)
{
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "minimal");
    ::testing::InitGoogleTest(&argc, argv);
    QApplication application{argc, argv};
    return RUN_ALL_TESTS();
}
