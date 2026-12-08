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

#include "desktop_session.hpp"

#include <qt/application/control/media_controls.hpp>
#include <qt/application/library/queue_library_migration.hpp>
#include <qt/application/player_application.hpp>
#include <qt/localization/localization.hpp>
#include <qt/widgets/shell/main_window.hpp>

#include <QApplication>
#include <QDebug>
#include <QSettings>

#include <memory>
#include <utility>

namespace wiola::app {

int run_desktop_session(QSettings& settings, PlayerRuntimeConfig config)
{
    auto localization = std::make_shared<gui::Localization>(settings);
    const QueueLibraryMigration migration{settings};

    if (migration.migrate(settings) != persistence::qt::LibraryStoreResult{})
        qWarning("Could not migrate the queued tracks into the library");

    PlayerApplication player{std::move(config)};
    gui::MainWindow window{player.playback(), player.library(), player.preferences(), localization};

    player.observe(
        window, [&window](const auto& presentation) { window.update_after_pump(presentation); },
        [&window] { window.refresh(); }
    );
    window.show();

    MediaControls media{player.control().handle(), window};
    QObject::connect(&player, &PlayerApplication::pumped, &media,
        [&media](const auto&) { media.poll(); });

    const int result = QApplication::exec();

    media.stop();

    if (!player.shutdown()) {
        qCritical("Could not flush player data during shutdown");
        return 1;
    }

    return result;
}

} // namespace wiola::app
