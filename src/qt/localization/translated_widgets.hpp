/**
 * @file
 * @brief Explicit translation bindings for generated form labels and menu actions.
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

#include "text.hpp"

#include <QAction>
#include <QFormLayout>
#include <QLabel>
#include <QMenu>

#include <utility>

namespace wiola::gui {

template<typename Producer>
void add_translated_row(QFormLayout& form, QWidget& field, Producer produce)
{
    auto* label = Text::make<QLabel>(field.parentWidget(), std::move(produce));
    form.addRow(label, &field);
}

template<typename Menu, typename Producer>
QMenu* add_translated_menu(Menu& parent, Producer produce)
{
    auto* menu = parent.addMenu(QString{});
    Text::bind(*menu, &QMenu::setTitle, std::move(produce));

    return menu;
}

template<typename Producer>
QAction* add_translated_action(QMenu& menu, Producer produce)
{
    auto* action = Text::make<QAction>(&menu, std::move(produce));
    menu.addAction(action);

    return action;
}

} // namespace wiola::gui
