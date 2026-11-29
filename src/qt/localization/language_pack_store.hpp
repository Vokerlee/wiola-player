/**
 * @file
 * @brief User-installed translation catalogs and atomic pack-file operations.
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

#include "language_catalog.hpp"

#include <QString>

#include <variant>
#include <vector>

namespace wiola::gui {

using LanguagePackResult = std::variant<LanguageCatalog, LanguageError>;

/// One managed directory; installed file names are stable identities, never selection paths.
class LanguagePackStore final {
public:
    explicit LanguagePackStore(QString directory);

    [[nodiscard]] const QString& directory() const { return directory_; }

    [[nodiscard]] std::vector<LanguageCatalog> catalogs() const;
    [[nodiscard]] LanguagePackResult install(const QString& source, const QString& replace = {});
    [[nodiscard]] LanguageError remove(const QString& id);
    [[nodiscard]] LanguageError export_template(const QString& destination) const;

private:
    [[nodiscard]] std::variant<QString, LanguageError> path(const QString& id) const;

    QString directory_;
};

} // namespace wiola::gui
