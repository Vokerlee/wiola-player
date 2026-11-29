/**
 * @file
 * @brief Application-owned translation lifetime and transactional language preference changes.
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

#include "language_pack_store.hpp"

#include <QLocale>
#include <QObject>
#include <QSettings>
#include <QTranslator>

#include <memory>
#include <vector>

namespace wiola::gui {

/// One application-owned session. Presentation borrows no translator or settings object.
class Localization final : public QObject {
    Q_OBJECT

public:
    explicit Localization(const QSettings& settings,
        QStringList system_languages = QLocale::system().uiLanguages(),
        QString resource_root = ":/wiola/i18n", QString pack_directory = {});
    ~Localization() override;

    [[nodiscard]] const std::vector<LanguageCatalog>& catalogs() const { return catalogs_; }

    /// Empty means follow the system; otherwise this is a catalog selection key.
    [[nodiscard]] const QString& requested() const { return requested_; }

    /// Locale metadata of the catalog currently supplying application text.
    [[nodiscard]] const QString& active() const { return active_; }

    [[nodiscard]] LanguageError restore_error() const { return restore_error_; }

    [[nodiscard]] LanguageError select(const QString& requested);
    [[nodiscard]] LanguagePackResult install_pack(const QString& source, QString replace = {});
    [[nodiscard]] LanguageError remove_pack(QString id);
    [[nodiscard]] LanguageError export_template(const QString& destination) const;

    [[nodiscard]] const QString& pack_directory() const { return packs_.directory(); }

signals:
    void catalogs_changed();
    void changed();

private:
    LanguageError apply(const QString& requested, bool persist);
    void reload_catalogs();

    QString settings_file_;
    QSettings::Format settings_format_;
    QString catalog_root_, qt_catalog_root_;
    LanguagePackStore packs_;
    QStringList system_languages_;
    std::vector<LanguageCatalog> catalogs_;
    // QTranslator borrows this allocation; destroy the translator before releasing the bytes.
    QByteArray translation_data_;
    std::unique_ptr<QTranslator> translator_, qt_translator_, source_translator_;
    QString requested_;
    QString active_{"en"};
    QString active_catalog_;
    LanguageError restore_error_{LanguageError::none};
};

} // namespace wiola::gui
