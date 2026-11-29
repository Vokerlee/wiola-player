/**
 * @file
 * @brief Bundled translation discovery and locale matching.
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

#include <QByteArray>
#include <QLatin1StringView>
#include <QString>
#include <QStringList>

#include <span>
#include <variant>
#include <vector>

namespace wiola::gui {

enum class LanguageError {
    none,
    unsupported,
    catalog,
    settings,
    io,
    too_large,
    duplicate,
    not_installed,
    language_mismatch,
};

inline constexpr QLatin1StringView installed_catalog_prefix{"user:"};

struct LanguageCatalog {
    QString code;
    QString native_name;
    QString resource;
    QString id{};

    [[nodiscard]] QString key() const { return id.isEmpty() ? code : id; }

    [[nodiscard]] bool installed() const { return id.startsWith(installed_catalog_prefix); }

    bool operator==(const LanguageCatalog&) const = default;
};

/// Owns the bytes used to inspect a self-contained Qt translation catalog.
struct LanguageCatalogData {
    LanguageCatalog catalog;
    QByteArray bytes;
};

inline constexpr qsizetype max_language_catalog_bytes = 8 * 1024 * 1024;

[[nodiscard]] std::variant<LanguageCatalogData, LanguageError>
read_language_catalog(const QString& file);

[[nodiscard]] std::vector<LanguageCatalog> language_catalogs(const QString& root);
[[nodiscard]] QString resolve_language(const QString& requested,
    std::span<const LanguageCatalog> available, const QStringList& system_languages);

} // namespace wiola::gui
