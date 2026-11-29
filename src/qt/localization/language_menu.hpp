/**
 * @file
 * @brief Language choices built from bundled catalog metadata.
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

#include "localization.hpp"

#include <QMenu>

#include <functional>
#include <memory>

namespace wiola::gui {

/// Presentation boundary for modal file choices, confirmation and actionable pack errors.
class LanguagePackDialogs {
public:
    virtual ~LanguagePackDialogs() = default;
    [[nodiscard]] virtual QString import_file(QWidget& parent) = 0;
    [[nodiscard]] virtual QString export_file(QWidget& parent) = 0;
    [[nodiscard]] virtual bool confirm_remove(QWidget& parent, const QString& name) = 0;
    virtual void show_error(QWidget& parent, LanguageError error) = 0;
};

[[nodiscard]] QString language_pack_error_message(LanguageError error);

void add_language_menu(QMenu& view, std::shared_ptr<Localization> localization,
    std::function<void(LanguageError)> failed, std::shared_ptr<LanguagePackDialogs> dialogs = {});

} // namespace wiola::gui
