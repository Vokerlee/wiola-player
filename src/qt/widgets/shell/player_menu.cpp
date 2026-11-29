/**
 * @file
 * @brief A length of time, written the way a listener reads it.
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

#include "player_menu.hpp"

#include <qt/localization/translated_widgets.hpp>

#include <QMenu>

namespace wiola::gui {

PlayerMenus build_player_menus(QMenuBar& bar, PlayerActions& actions, QObject& receiver,
    PlayerFileCommands commands)
{
    auto* file = add_translated_menu(bar, [] { return Text::tr("&File"); });

    for (const auto id : {PlayerAction::open, PlayerAction::add})
        file->addAction(actions.action(id));

    file->addSeparator();
    QObject::connect(add_translated_action(*file, [] { return Text::tr("Open folder..."); }),
        &QAction::triggered, &receiver, std::move(commands.open_folder));

    file->addSeparator();
    QObject::connect(add_translated_action(*file, [] { return Text::tr("Import playlist..."); }),
        &QAction::triggered, &receiver, std::move(commands.import_playlist));

    QObject::connect(add_translated_action(*file, [] { return Text::tr("Save playlist as..."); }),
        &QAction::triggered, &receiver, std::move(commands.export_playlist));

    file->addSeparator();
    QObject::connect(add_translated_action(*file, [] { return Text::tr("Retry saving library"); }),
        &QAction::triggered, &receiver, std::move(commands.retry_save));

    auto* playback = add_translated_menu(bar, [] { return Text::tr("&Playback"); });

    for (const auto id :
        {PlayerAction::previous, PlayerAction::play, PlayerAction::next, PlayerAction::stop})
        playback->addAction(actions.action(id));

    playback->addAction(actions.action(PlayerAction::clear));
    playback->addSeparator();

    for (const auto id : {PlayerAction::repeat, PlayerAction::shuffle})
        playback->addAction(actions.action(id));

    auto* view = add_translated_menu(bar, [] { return Text::tr("&View"); });
    auto* tools = add_translated_menu(bar, [] { return Text::tr("&Tools"); });
    tools->addAction(actions.action(PlayerAction::equalizer));

    return {view, tools};
}

} // namespace wiola::gui
