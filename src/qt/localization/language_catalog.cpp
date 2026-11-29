/**
 * @file
 * @brief Catalog metadata and exact-to-base locale fallback without language switches.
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

#include "language_catalog.hpp"

#include <QDir>
#include <QFile>
#include <QLocale>
#include <QTranslator>

#include <algorithm>
#include <optional>

namespace wiola::gui {
namespace {

QString normalized(QString code)
{
    return code.replace('-', '_').toLower();
}

std::optional<QString> match(const QString& requested, std::span<const LanguageCatalog> available)
{
    if (requested.isEmpty() || requested.size() > 64)
        return {};

    QString candidate = normalized(requested);

    while (!candidate.isEmpty()) {
        for (const auto& catalog : available)
            if (normalized(catalog.code) == candidate)
                return catalog.key();

        const auto separator = candidate.lastIndexOf('_');

        if (separator < 0)
            break;

        candidate.truncate(separator);
    }

    return {};
}

} // namespace

std::variant<LanguageCatalogData, LanguageError> read_language_catalog(const QString& path)
{
    QFile file{path};

    const auto opened = file.open(QIODevice::ReadOnly);
    auto bytes = opened ? file.read(max_language_catalog_bytes + 1) : QByteArray{};

    if (!opened || file.error() != QFileDevice::NoError)
        return LanguageError::io;

    if (bytes.size() > max_language_catalog_bytes)
        return LanguageError::too_large;

    QTranslator translator;

    if (!translator.load(reinterpret_cast<const uchar*>(bytes.constData()), bytes.size()) ||
        translator.language().isEmpty())
        return LanguageError::catalog;

    const auto code = translator.language();
    const QLocale locale{code};

    if (locale.language() == QLocale::C)
        return LanguageError::catalog;

    auto name = locale.nativeLanguageName();

    if (!name.isEmpty())
        name[0] = name[0].toUpper();

    return LanguageCatalogData{
        {code, std::move(name), path},
        std::move(bytes)
    };
}

std::vector<LanguageCatalog> language_catalogs(const QString& root)
{
    std::vector<LanguageCatalog> result;
    const QDir directory{root};

    for (const auto& file : directory.entryList({"wiola_*.qm"}, QDir::Files, QDir::Name)) {
        auto inspected = read_language_catalog(directory.filePath(file));
        auto* data = std::get_if<LanguageCatalogData>(&inspected);

        if (!data || std::ranges::any_of(result, [&](const auto& entry) {
                return entry.code == data->catalog.code;
            }))
            continue;

        result.push_back(std::move(data->catalog));
    }

    return result;
}

QString resolve_language(const QString& requested, std::span<const LanguageCatalog> available,
    const QStringList& system_languages)
{
    if (!requested.isEmpty())
        return match(requested, available).value_or("en");

    for (const auto& preference : system_languages)
        if (const auto code = match(preference, available))
            return *code;

    return "en";
}

} // namespace wiola::gui
