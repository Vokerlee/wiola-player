/**
 * @file
 * @brief Desktop discovery ownership for optional localhost control.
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

#include <allocation_failure.hpp>
#include <app/control/tests/support.hpp>
#include <qt/application/control/local_control_host.hpp>
#include <wiola/qt/paths.hpp>

#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <remote/tests/wire_client.hpp>

#include <future>
#include <thread>

namespace {

using namespace wiola;
using namespace wiola::app;
using namespace wiola::app::test;

TEST_F(PlayerControlTest, LocalControlDiscoveryIsOwnedAtomicAndLockedPerService)
{
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const auto path = directory.filePath("controller.json");
    PlayerControl control{playback, volume};
    const LocalControlOptions options{platform::qt::QtPathAdapter::from_qt(path)};
    {
        LocalControlHost host{control.handle(), options};
        QFile file{path};
        ASSERT_TRUE(file.open(QIODevice::ReadOnly));
        const auto value = QJsonDocument::fromJson(file.readAll()).object();
        EXPECT_EQ(value.value("version").toInt(), 1);
        EXPECT_TRUE(value.value("url").toString().startsWith("ws://127.0.0.1:"));
        EXPECT_GE(value.value("token").toString().size(), 32);
        file.close();
#ifndef _WIN32
        EXPECT_FALSE(QFile::permissions(path) &
            (QFile::ReadGroup | QFile::WriteGroup | QFile::ReadOther | QFile::WriteOther));
#endif
        EXPECT_THROW(LocalControlHost(control.handle(), options), std::runtime_error);
        host.poll();
        host.stop();
        EXPECT_FALSE(QFile::exists(path));
        host.poll();
    }
    LocalControlHost replacement{control.handle(), options};
    EXPECT_TRUE(QFile::exists(path));
}

TEST_F(PlayerControlTest, LocalControlDiscoveryKeepsAFileReplacedByItsOwner)
{
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const auto path = directory.filePath("controller.json");
    PlayerControl control{playback, volume};
    {
        LocalControlHost host{control.handle(), {platform::qt::QtPathAdapter::from_qt(path)}};
        QFile file{path};
        ASSERT_TRUE(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        ASSERT_GT(file.write("replaced manually"), 0);
        file.close();
    }
    QFile file{path};
    ASSERT_TRUE(file.open(QIODevice::ReadOnly));
    EXPECT_EQ(file.readAll(), "replaced manually");
}

TEST_F(PlayerControlTest, LocalControlDiscoveryRejectsUnavailableDestinations)
{
    PlayerControl control{playback, volume};
    EXPECT_THROW(LocalControlHost(control.handle(), {}), std::runtime_error);
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const auto root = platform::qt::QtPathAdapter::from_qt(directory.path());
    EXPECT_THROW(LocalControlHost(control.handle(), {root}), std::runtime_error);
}

TEST_F(PlayerControlTest, LocalControlHostRetiresWhenTheNativeOwnerExpires)
{
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const auto path = directory.filePath("controller.json");
    auto control = std::make_unique<PlayerControl>(playback, volume);
    LocalControlHost host{control->handle(), {platform::qt::QtPathAdapter::from_qt(path)}};
    control.reset();
    host.poll();
    EXPECT_FALSE(QFile::exists(path));
    EXPECT_TRUE(playback.accepting());
}

#if WIOLA_TEST_ALLOCATOR_REPLACEMENT
TEST_F(PlayerControlTest, LocalControlRuntimeFailureKeepsThePlayingTrackAlive)
{
    ASSERT_TRUE(load(playback));
    PlayerControl control{playback, volume};
    static_cast<void>(control.set_playback(PlaybackIntent::playing));
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const auto path = directory.filePath("controller.json");
    LocalControlHost host{control.handle(), {platform::qt::QtPathAdapter::from_qt(path)}};
    QFile file{path};
    ASSERT_TRUE(file.open(QIODevice::ReadOnly));
    const auto value = QJsonDocument::fromJson(file.readAll()).object();
    file.close();
    const remote::ConnectionInfo info{value.value("url").toString().toStdString(),
        value.value("token").toString().toStdString(),
        static_cast<std::uint32_t>(value.value("version").toInt())};
    remote::test::Client client{info};
    ASSERT_TRUE(client.exchange(remote::test::opening(info)).as_object().contains("result"));

    auto subscription = std::async(std::launch::async, [&] {
        return client.exchange(boost::json::parse(
            R"({"jsonrpc":"2.0","id":"1","method":"session.subscribe","params":{"enabled":true}})"
        ));
    });
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{5};
    while (subscription.wait_for(std::chrono::seconds{}) != std::future_status::ready &&
        std::chrono::steady_clock::now() < deadline) {
        host.poll();
        std::this_thread::yield();
    }
    if (subscription.wait_for(std::chrono::seconds{}) != std::future_status::ready)
        host.stop();
    ASSERT_TRUE(subscription.get().at("result").at("subscribed").as_bool());

    // Active state publication can allocate. A one-shot fault lets the recovery path execute
    // normally, and must retire only the optional controller, independently of audio playback.
    const auto failure_deadline = std::chrono::steady_clock::now() + std::chrono::seconds{2};
    while (QFile::exists(path) && std::chrono::steady_clock::now() < failure_deadline) {
        {
            wiola::testing::AllocationFailure failure{0,
                wiola::testing::AllocationFailure::Mode::once};
            host.poll();
        }
        std::this_thread::yield();
    }
    EXPECT_FALSE(QFile::exists(path));
    EXPECT_TRUE(playback.playing());
    EXPECT_TRUE(control.state().accepting);
}
#endif

} // namespace

int main(int argc, char** argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    QCoreApplication application{argc, argv};
    return RUN_ALL_TESTS();
}
