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
#include <QThread>

#include <algorithm>

static void initialize_translations()
{
    Q_INIT_RESOURCE(wiola_translations);
#ifdef WIOLA_HAS_QT_TRANSLATIONS
    Q_INIT_RESOURCE(wiola_qt_translations);
#endif
}

namespace wiola::gui {

Localization::Localization(const QSettings& settings, QStringList system_languages, QString root)
    : settings_file_{settings.fileName()}
    , settings_format_{settings.format()}
    , qt_catalog_root_{root + "/qt"}
    , system_languages_{std::move(system_languages)}
{
    Q_ASSERT(QCoreApplication::instance() &&
        QCoreApplication::instance()->thread() == QThread::currentThread());
    initialize_translations();
    catalogs_ = language_catalogs(root);
    QSettings stored{settings_file_, settings_format_};
    const auto saved = stored.value("interface/language").toString();
    restore_error_ =
        apply(saved.isEmpty() ? QString{} : resolve_language(saved, catalogs_, system_languages_),
            false);
}

Localization::~Localization()
{
    if (translator_)
        QCoreApplication::removeTranslator(translator_.get());

    if (qt_translator_)
        QCoreApplication::removeTranslator(qt_translator_.get());
}

LanguageError Localization::select(const QString& requested)
{
    return apply(requested, true);
}

LanguageError Localization::apply(const QString& requested, bool persist)
{
    Q_ASSERT(QThread::currentThread() == thread());

    if (!requested.isEmpty() && !std::ranges::any_of(catalogs_, [&](const auto& catalog) {
            return catalog.code == requested;
        }))
        return LanguageError::unsupported;

    const auto code = resolve_language(requested, catalogs_, system_languages_);
    const auto found = std::ranges::find(catalogs_, code, &LanguageCatalog::code);

    if (found == catalogs_.end())
        return LanguageError::catalog;

    auto candidate = std::make_unique<QTranslator>();

    if (!candidate->load(found->resource))
        return LanguageError::catalog;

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

    if (active_ != code || !translator_) {
        if (qt_candidate)
            QCoreApplication::installTranslator(qt_candidate.get());

        QCoreApplication::installTranslator(candidate.get());

        if (translator_)
            QCoreApplication::removeTranslator(translator_.get());

        if (qt_translator_)
            QCoreApplication::removeTranslator(qt_translator_.get());

        translator_ = std::move(candidate);
        qt_translator_ = std::move(qt_candidate);
        active_ = code;
    }

    emit changed();

    return LanguageError::none;
}

} // namespace wiola::gui
