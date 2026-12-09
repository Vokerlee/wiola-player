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

#include <wiola/app/media_session/system_media.hpp>

#include <gtest/gtest.h>

#ifdef _WIN32
#include <windows.h>
#endif

#include <memory>
#include <thread>
#include <type_traits>

namespace wiola::app {
namespace {

TEST(MediaInbox, BoundedHandoffRetainsOrderAndRejectsLateCallbacks)
{
    auto inbox = std::make_shared<MediaCommandInbox>();
    std::thread producer{[inbox] {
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

#ifndef _WIN32
TEST(SystemMediaFallback, LeavesBackgroundRoutingToTheOperatingSystem)
{
    EXPECT_FALSE(make_system_media_session(0, std::make_shared<MediaCommandInbox>()));
}
#else
struct WindowDeleter {
    void operator()(HWND window) const noexcept { DestroyWindow(window); }
};

TEST(SystemMediaWindows, RegistersANativeWindowWithoutAToolkitOrAudioDriver)
{
    using Window = std::unique_ptr<std::remove_pointer_t<HWND>, WindowDeleter>;
    Window window{CreateWindowExW(0, L"STATIC", L"Wiola media session test",
        WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT, 320, 200, nullptr, nullptr,
        GetModuleHandleW(nullptr), nullptr)};
    ASSERT_NE(window, nullptr);
    const auto inbox = std::make_shared<MediaCommandInbox>();
    auto session = make_system_media_session(reinterpret_cast<std::uintptr_t>(window.get()), inbox);
    ASSERT_NE(session, nullptr);
    EXPECT_FALSE(session->active());

    session->update({true, MediaPlayback::playing, "Русское название"});
    EXPECT_TRUE(session->active());
    session->update({true, MediaPlayback::paused, "Paused track"});
    EXPECT_TRUE(session->active());
    session->update({true, MediaPlayback::stopped, "Stopped track"});
    EXPECT_TRUE(session->active());
    session->update({false, MediaPlayback::stopped, {}});
    EXPECT_FALSE(session->active());

    inbox->close();
    session.reset();
}
#endif

} // namespace
} // namespace wiola::app
