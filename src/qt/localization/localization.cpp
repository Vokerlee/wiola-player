/**
 * @file
 * @brief Prepare and persist a catalog choice before replacing the installed translator.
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

#include "localization.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QThread>

#include <algorithm>
#include <iterator>

static void initialize_translations()
{
    Q_INIT_RESOURCE(wiola_translations);
#ifdef WIOLA_HAS_QT_TRANSLATIONS
    Q_INIT_RESOURCE(wiola_qt_translations);
#endif
}

namespace wiola::gui {

Localization::Localization(const QSettings& settings, QStringList system_languages, QString root,
    QString pack_directory)
    : settings_file_{settings.fileName()}
    , settings_format_{settings.format()}
    , catalog_root_{std::move(root)}
    , qt_catalog_root_{catalog_root_ + "/qt"}
    , packs_{pack_directory.isEmpty() ? QFileInfo{settings.fileName()}.dir().filePath("languages")
                                      : std::move(pack_directory)}
    , system_languages_{std::move(system_languages)}
{
    Q_ASSERT(QCoreApplication::instance() &&
        QCoreApplication::instance()->thread() == QThread::currentThread());
    initialize_translations();
    reload_catalogs();
    const auto source = std::ranges::find_if(catalogs_,
        [](const auto& catalog) { return !catalog.installed() && catalog.code == "en"; });

    if (source != catalogs_.end()) {
        auto fallback = std::make_unique<QTranslator>();

        if (fallback->load(source->resource)) {
            QCoreApplication::installTranslator(fallback.get());
            source_translator_ = std::move(fallback);
        }
    }

    QSettings stored{settings_file_, settings_format_};
    const auto saved = stored.value("interface/language").toString();
    const auto installed =
        std::ranges::any_of(catalogs_, [&](const auto& catalog) { return catalog.key() == saved; });
    restore_error_ =
        apply(saved.isEmpty() || installed ? saved
                                           : resolve_language(saved, catalogs_, system_languages_),
            false);
}

Localization::~Localization()
{
    if (translator_)
        QCoreApplication::removeTranslator(translator_.get());

    if (qt_translator_)
        QCoreApplication::removeTranslator(qt_translator_.get());

    if (source_translator_)
        QCoreApplication::removeTranslator(source_translator_.get());
}

LanguageError Localization::select(const QString& requested)
{
    return apply(requested, true);
}

void Localization::reload_catalogs()
{
    catalogs_ = language_catalogs(catalog_root_);
    auto installed = packs_.catalogs();
    catalogs_.insert(catalogs_.end(), std::make_move_iterator(installed.begin()),
        std::make_move_iterator(installed.end()));
}

LanguagePackResult Localization::install_pack(const QString& source, QString replace)
{
    Q_ASSERT(QThread::currentThread() == thread());
    const auto result = packs_.install(source, replace);

    if (std::holds_alternative<LanguageError>(result))
        return result;

    reload_catalogs();
    emit catalogs_changed();

    if (!replace.isEmpty() && active_catalog_ == replace) {
        if (const auto error = apply(requested_, false); error != LanguageError::none)
            return error;
    }

    return result;
}

LanguageError Localization::remove_pack(QString id)
{
    Q_ASSERT(QThread::currentThread() == thread());
    const auto found = std::ranges::find_if(catalogs_,
        [&](const auto& catalog) { return catalog.key() == id && catalog.installed(); });

    if (found == catalogs_.end())
        return LanguageError::not_installed;

    // A successful switch is a precondition for removing the selected catalog.
    if (active_catalog_ == id) {
        const auto fallback = resolve_language(found->code, language_catalogs(catalog_root_), {});

        if (const auto error = select(fallback); error != LanguageError::none)
            return error;
    }

    const auto error = packs_.remove(id);
    reload_catalogs();
    emit catalogs_changed();

    return error;
}

LanguageError Localization::export_template(const QString& destination) const
{
    return packs_.export_template(destination);
}

LanguageError Localization::apply(const QString& requested, bool persist)
{
    Q_ASSERT(QThread::currentThread() == thread());

    if (!requested.isEmpty() && !std::ranges::any_of(catalogs_, [&](const auto& catalog) {
            return catalog.key() == requested;
        }))
        return LanguageError::unsupported;

    const auto key =
        requested.isEmpty() ? resolve_language({}, catalogs_, system_languages_) : requested;
    const auto found =
        std::ranges::find_if(catalogs_, [&](const auto& catalog) { return catalog.key() == key; });

    if (found == catalogs_.end())
        return LanguageError::catalog;

    auto catalog = read_language_catalog(found->resource);
    auto* data = std::get_if<LanguageCatalogData>(&catalog);

    if (!data)
        return LanguageError::catalog;

    auto candidate = std::make_unique<QTranslator>();
    [[maybe_unused]] const auto loaded =
        candidate->load(reinterpret_cast<const uchar*>(data->bytes.constData()),
            data->bytes.size());
    Q_ASSERT(loaded);
    const auto code = found->code;

    auto qt_candidate = std::make_unique<QTranslator>();

    if (!qt_candidate->load(QLocale{code}, "qtbase", "_", qt_catalog_root_))
        qt_candidate.reset();

    if (persist) {
        QSettings stored{settings_file_, settings_format_};
        const auto previous = stored.value("interface/language");
        stored.setValue("interface/language", requested);
        stored.sync();

        if (stored.status() != QSettings::NoError) {
            if (previous.isValid())
                stored.setValue("interface/language", previous);
            else
                stored.remove("interface/language");

            return LanguageError::settings;
        }
    }

    requested_ = requested;

    if (qt_candidate)
        QCoreApplication::installTranslator(qt_candidate.get());

    QCoreApplication::installTranslator(candidate.get());

    if (translator_)
        QCoreApplication::removeTranslator(translator_.get());

    if (qt_translator_)
        QCoreApplication::removeTranslator(qt_translator_.get());

    // The old translator must be destroyed before its backing allocation is replaced.
    translator_ = std::move(candidate);
    translation_data_ = std::move(data->bytes);
    qt_translator_ = std::move(qt_candidate);
    active_ = code;
    active_catalog_ = key;

    emit changed();

    return LanguageError::none;
}

} // namespace wiola::gui
