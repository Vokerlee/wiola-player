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

#include "language_pack_store.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QSaveFile>

#include <algorithm>

static void initialize_authoring()
{
    Q_INIT_RESOURCE(wiola_translation_template);
}

namespace wiola::gui {
namespace {

LanguageCatalog installed_catalog(LanguageCatalog catalog, const QString& path)
{
    const QFileInfo file{path};
    catalog.resource = path;
    catalog.id = QString{installed_catalog_prefix} + file.fileName();
    catalog.native_name += " — " + file.completeBaseName();

    return catalog;
}

LanguageError save(const QString& path, QByteArrayView bytes)
{
    QSaveFile file{path};

    if (!file.open(QIODevice::WriteOnly) ||
        file.write(bytes.data(), bytes.size()) != bytes.size() || !file.commit())
        return LanguageError::io;

    return LanguageError::none;
}

} // namespace

LanguagePackStore::LanguagePackStore(QString directory)
    : directory_{QDir{directory}.absolutePath()}
{
}

std::vector<LanguageCatalog> LanguagePackStore::catalogs() const
{
    std::vector<LanguageCatalog> result;
    const QDir directory{directory_};

    for (const auto& file :
        directory.entryInfoList({"*.qm"}, QDir::Files | QDir::NoSymLinks, QDir::Name)) {
        auto inspected = read_language_catalog(file.absoluteFilePath());

        if (auto* data = std::get_if<LanguageCatalogData>(&inspected))
            result.push_back(installed_catalog(std::move(data->catalog), file.absoluteFilePath()));
    }

    return result;
}

std::variant<QString, LanguageError> LanguagePackStore::path(const QString& id) const
{
    if (!id.startsWith(installed_catalog_prefix))
        return LanguageError::not_installed;

    const auto name = id.sliced(installed_catalog_prefix.size());

    if (name.isEmpty() || name.contains('/') || name.contains('\\') ||
        !name.endsWith(".qm", Qt::CaseInsensitive))
        return LanguageError::not_installed;

    const auto target = QDir{directory_}.filePath(name);

    if (QFileInfo{target}.isSymbolicLink())
        return LanguageError::io;

    return target;
}

LanguagePackResult LanguagePackStore::install(const QString& source, const QString& replace)
{
    auto result = read_language_catalog(source);
    auto* data = std::get_if<LanguageCatalogData>(&result);

    if (!data)
        return std::get<LanguageError>(result);

    const auto id = replace.isEmpty()
        ? QString{installed_catalog_prefix} + QFileInfo{source}.fileName()
        : replace;
    const auto location = path(id);
    const auto* target = std::get_if<QString>(&location);

    if (!target)
        return std::get<LanguageError>(location);

    if (!replace.isEmpty()) {
        const auto existing = catalogs();
        const auto found = std::ranges::find(existing, replace, &LanguageCatalog::id);

        if (found == existing.end())
            return LanguageError::not_installed;

        if (QLocale{found->code} != QLocale{data->catalog.code})
            return LanguageError::language_mismatch;
    } else if (QFileInfo::exists(*target))
        return LanguageError::duplicate;

    if (!QDir{}.mkpath(directory_) || save(*target, data->bytes) != LanguageError::none)
        return LanguageError::io;

    return installed_catalog(std::move(data->catalog), *target);
}

LanguageError LanguagePackStore::remove(const QString& id)
{
    const auto location = path(id);
    const auto* target = std::get_if<QString>(&location);

    if (!target)
        return std::get<LanguageError>(location);

    return QFile::remove(*target) ? LanguageError::none : LanguageError::io;
}

LanguageError LanguagePackStore::export_template(const QString& destination) const
{
    initialize_authoring();
    QFile source{":/wiola/authoring/wiola_template.ts"};

    [[maybe_unused]] const auto opened = source.open(QIODevice::ReadOnly);
    Q_ASSERT(opened);

    return save(destination, source.readAll());
}

} // namespace wiola::gui
