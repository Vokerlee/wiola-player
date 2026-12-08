/**
 * @file
 * @brief Desktop session composition and orderly event-loop shutdown.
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

#include <fakes/output.hpp>
#include <fixtures/wav.hpp>
#include <qt/application/player_application.hpp>
#include <qt/desktop_session.hpp>
#include <qt/widgets/shell/main_window.hpp>
#include <qt/widgets/shell/saved_playlist_manager.hpp>
#include <qt/widgets/tests/support/gui_interaction.hpp>
#include <wiola/media/codecs/ffmpeg/composition.hpp>
#include <wiola/qt/paths.hpp>

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPointer>
#include <QSettings>
#include <QTimer>
#include <gtest/gtest.h>

#include <atomic>

namespace {

TEST(DesktopSession, RunsTheRealWindowAndPlaybackPumpThenDestroysTheSessionCleanly)
{
    wiola::testing::IsolatedSettings isolated;
    QSettings settings{QSettings::IniFormat, QSettings::UserScope, "wiola-player", "settings"};
    const auto source = wiola::testing::write_wav("session.wav", wiola::testing::source_rate,
        wiola::platform::qt::QtPathAdapter::from_qt(isolated.path()));
    wiola::app::PlayerRuntimeConfig config;
    config.provider = wiola::codec::ffmpeg::make_provider();
    config.output = wiola::testing::passive_output;
    config.pump_interval = std::chrono::milliseconds{1};
    config.presentation_interval = std::chrono::milliseconds{1};
    const auto connection_file = QDir{isolated.path()}.filePath("control.json");
    config.local_control = wiola::app::LocalControlOptions{
        wiola::platform::qt::QtPathAdapter::from_qt(connection_file)};

    QPointer<wiola::gui::MainWindow> observed;
    bool opened{}, loaded{};
    QTimer driver;
    QObject::connect(&driver, &QTimer::timeout, [&] {
        if (!observed)
            for (auto* widget : QApplication::topLevelWidgets())
                if (auto* window = qobject_cast<wiola::gui::MainWindow*>(widget);
                    window && window->isVisible())
                    observed = window;

        if (!observed)
            return;

        if (!opened) {
            opened = true;
            observed->open({source});
        } else if (observed->windowTitle() ==
            wiola::platform::qt::QtPathAdapter::to_qt(source.filename())) {
            loaded = true;
            observed->close();
        }
    });
    driver.start(1);
    QTimer deadline;
    deadline.setSingleShot(true);
    QObject::connect(&deadline, &QTimer::timeout, [] { QApplication::exit(97); });
    deadline.start(5000);

    EXPECT_EQ(wiola::app::run_desktop_session(settings, std::move(config)), 0);
    driver.stop();
    deadline.stop();
    EXPECT_TRUE(opened);
    EXPECT_TRUE(loaded);
    EXPECT_TRUE(observed.isNull());
    EXPECT_FALSE(QFile::exists(connection_file));
}

TEST(DesktopSession, MigrationReadFailureKeepsTheWindowUsableAndShutdownReportsFailedSaving)
{
    wiola::testing::IsolatedSettings isolated;
    QSettings settings{QSettings::IniFormat, QSettings::UserScope, "wiola-player", "settings"};
    const auto directory = QFileInfo{settings.fileName()}.dir();
    ASSERT_TRUE(directory.mkpath("."));
    QFile corrupt{directory.filePath("library.json")};
    ASSERT_TRUE(corrupt.open(QIODevice::WriteOnly));
    ASSERT_GT(corrupt.write("invalid library"), 0);
    corrupt.close();

    std::atomic<int> attempts{};
    wiola::app::PlayerRuntimeConfig config;
    config.provider = wiola::codec::ffmpeg::make_provider();
    config.output = wiola::testing::passive_output;
    config.library_output =
        [&](const auto&) -> std::unique_ptr<wiola::persistence::qt::AtomicOutput> {
        ++attempts;
        return {};
    };
    bool edited{};
    QTimer driver;
    QObject::connect(&driver, &QTimer::timeout, [&] {
        for (auto* widget : QApplication::topLevelWidgets())
            if (auto* window = qobject_cast<wiola::gui::MainWindow*>(widget);
                window && window->isVisible()) {
                auto* playlists = static_cast<wiola::gui::SavedPlaylistManager*>(
                    window->findChild<QWidget*>("savedPlaylistManager")
                );
                EXPECT_NE(playlists, nullptr);
                if (playlists)
                    edited = playlists->create("Session change");
                window->close();
                driver.stop();
                return;
            }
    });
    driver.start(1);
    QTimer deadline;
    deadline.setSingleShot(true);
    QObject::connect(&deadline, &QTimer::timeout, [] { QApplication::exit(97); });
    deadline.start(5000);

    EXPECT_EQ(wiola::app::run_desktop_session(settings, std::move(config)), 1);
    deadline.stop();
    driver.stop();
    EXPECT_TRUE(edited);
    EXPECT_GT(attempts.load(), 0);
}

} // namespace

int main(int argc, char** argv)
{
    return wiola::testing::run_gui_tests(argc, argv);
}
