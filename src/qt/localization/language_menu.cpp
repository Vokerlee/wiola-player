/**
 * @file
 * @brief Stable locale choices and immediate language selection.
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

#include "language_menu.hpp"
#include "text.hpp"

#include <QActionGroup>

namespace wiola::gui {

void add_language_menu(QMenu& view, std::shared_ptr<Localization> localization,
    std::function<void(LanguageError)> failed)
{
    auto* menu = view.addMenu(QString{});
    menu->setObjectName("languageMenu");
    Text::bind(*menu, &QMenu::setTitle, [] { return Text::tr("Language"); });
    auto* choices = new QActionGroup{menu};
    choices->setExclusive(true);
    auto* system = choices->addAction(menu->addAction(QString{}));
    system->setData(QString{});
    Text::bind(*system, &QAction::setText, [] { return Text::tr("System language"); });

    for (const auto& catalog : localization->catalogs()) {
        auto* item = choices->addAction(menu->addAction(catalog.native_name));
        item->setData(catalog.code);
    }

    for (auto* item : choices->actions())
        item->setCheckable(true);

    const auto refresh = [choices, localization] {
        for (auto* item : choices->actions())
            item->setChecked(item->data().toString() == localization->requested());
    };
    refresh();
    QObject::connect(localization.get(), &Localization::changed, menu, refresh);
    QObject::connect(choices, &QActionGroup::triggered, menu,
        [localization, refresh, failed = std::move(failed)](QAction* item) {
            const auto error = localization->select(item->data().toString());
            refresh();

            if (error != LanguageError::none && failed)
                failed(error);
        });
}

} // namespace wiola::gui
