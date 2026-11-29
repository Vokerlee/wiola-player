/**
 * @file
 * @brief Language matching, persistence and translation lifetime behavior.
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

#include <qt/localization/language_menu.hpp>
#include <qt/localization/localization.hpp>
#include <qt/localization/text.hpp>

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSet>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QXmlStreamReader>
#include <gtest/gtest.h>

namespace {

using namespace wiola::gui;

class LocalizationTest : public ::testing::Test {
protected:
    QTemporaryDir directory;
    QSettings settings{directory.filePath("settings.ini"), QSettings::IniFormat};
};

TEST(LanguageCatalog, ResolvesExactRegionalAndSystemPreferencesWithoutLanguageSwitches)
{
    const std::vector<LanguageCatalog> catalogs{
        {"en",    "English",   "en.qm"},
        {"ru",    "Русский",   "ru.qm"},
        {"pt_BR", "Português", "pt.qm"}
    };

    EXPECT_EQ(resolve_language("RU-ru", catalogs, {}), "ru");
    EXPECT_EQ(resolve_language("pt-BR", catalogs, {}), "pt_BR");
    EXPECT_EQ(resolve_language("zz", catalogs, {"ru"}), "en");
    EXPECT_EQ(resolve_language({}, catalogs, {"zz", "ru-RU", "en-US"}), "ru");
    EXPECT_EQ(resolve_language({}, catalogs, {"zz"}), "en");
    EXPECT_EQ(resolve_language({}, {}, {"ru"}), "en");
    EXPECT_EQ(resolve_language(QString(65, 'x'), catalogs, {}), "en");
}

TEST_F(LocalizationTest, InstallsAndRestoresCatalogsWithoutRetainingSettingsOrReceivers)
{
    QLabel label;
    Text::bind(label, &QLabel::setText, [] { return Text::tr("Language"); });
    EXPECT_EQ(label.text(), "Language");

    {
        Localization localization{settings, {"en"}};
        ASSERT_EQ(localization.restore_error(), LanguageError::none);
        EXPECT_EQ(localization.active(), "en");
        EXPECT_EQ(localization.requested(), "");
        ASSERT_EQ(localization.select("ru"), LanguageError::none);
        QCoreApplication::processEvents();
        EXPECT_EQ(label.text(), QString::fromUtf8("Язык"));
        EXPECT_EQ(localization.active(), "ru");

        ASSERT_EQ(localization.select("en"), LanguageError::none);
        QCoreApplication::processEvents();
        EXPECT_EQ(label.text(), "Language");
        EXPECT_EQ(localization.select("../../missing"), LanguageError::unsupported);
        EXPECT_EQ(localization.active(), "en");

        ASSERT_EQ(localization.select("ru"), LanguageError::none);
    }

    QCoreApplication::processEvents();
    EXPECT_EQ(label.text(), "Language");
    QSettings restored{settings.fileName(), QSettings::IniFormat};
    EXPECT_EQ(restored.value("interface/language").toString(), "ru");
}

TEST_F(LocalizationTest, RestoresExplicitChoiceAndFollowsSystemLanguageOnlyWhenRequested)
{
    settings.setValue("interface/language", "ru_RU");
    settings.sync();
    Localization localization{settings, {"en"}};
    EXPECT_EQ(localization.active(), "ru");
    EXPECT_EQ(localization.requested(), "ru");

    ASSERT_EQ(localization.select({}), LanguageError::none);
    EXPECT_EQ(localization.active(), "en");
    EXPECT_TRUE(localization.requested().isEmpty());
}

TEST_F(LocalizationTest, MissingCatalogsAndFailedSavesPreserveTheInstalledLanguage)
{
    Localization missing{settings, {"en"}, directory.path()};
    EXPECT_EQ(missing.restore_error(), LanguageError::catalog);
    EXPECT_TRUE(missing.catalogs().empty());

    QSettings blocked{directory.path(), QSettings::IniFormat};
    Localization localization{blocked, {"en"}};
    EXPECT_EQ(localization.select("ru"), LanguageError::settings);
    EXPECT_EQ(localization.active(), "en");
    EXPECT_TRUE(localization.requested().isEmpty());
}

TEST_F(LocalizationTest, MenuUsesStableLocaleDataAndReceiverLifetimeScopesUpdates)
{
    auto localization = std::make_shared<Localization>(settings, QStringList{"en"});
    QMenu view;
    add_language_menu(view, localization, [](LanguageError) { ADD_FAILURE(); });
    auto* menu = view.findChild<QMenu*>("languageMenu");
    ASSERT_NE(menu, nullptr);

    QAction* russian{};
    for (auto* action : menu->actions())
        if (action->data().toString() == "ru")
            russian = action;

    ASSERT_NE(russian, nullptr);
    russian->trigger();
    QCoreApplication::processEvents();
    EXPECT_EQ(menu->title(), QString::fromUtf8("Язык"));
    EXPECT_TRUE(russian->isChecked());
    EXPECT_EQ(localization->active(), "ru");

    {
        QLabel temporary;
        Text::bind(temporary, &QLabel::setText, [] { return Text::tr("Language"); });
    }

    ASSERT_EQ(localization->select("en"), LanguageError::none);
    QCoreApplication::processEvents();
    EXPECT_EQ(menu->title(), "Language");
}

TEST_F(LocalizationTest, InvalidSavedLocaleFallsBackToSourceRatherThanTreatingInputAsAPath)
{
    settings.setValue("interface/language", "../../ru");
    settings.sync();
    Localization localization{settings, {"ru"}};

    EXPECT_EQ(localization.active(), "en");
    EXPECT_EQ(localization.requested(), "en");
}

TEST_F(LocalizationTest, DiscoverySkipsCorruptionAndDuplicatesAndSelectionRejectsRemovedCatalogs)
{
    Localization bundled{settings, {"en"}};
    ASSERT_TRUE(QFile::copy(":/wiola/i18n/wiola_en.qm", directory.filePath("wiola_en.qm")));
    ASSERT_TRUE(QFile::copy(":/wiola/i18n/wiola_ru.qm", directory.filePath("wiola_ru.qm")));
    ASSERT_TRUE(QFile::copy(":/wiola/i18n/wiola_ru.qm", directory.filePath("wiola_ru_copy.qm")));
    QFile broken{directory.filePath("wiola_broken.qm")};
    ASSERT_TRUE(broken.open(QIODevice::WriteOnly));
    ASSERT_GT(broken.write("not a translation catalog"), 0);
    broken.close();
    EXPECT_EQ(language_catalogs(directory.path()).size(), 2);

    Localization localized{settings, {"en"}, directory.path()};
    ASSERT_EQ(localized.restore_error(), LanguageError::none);
    ASSERT_TRUE(QFile::remove(directory.filePath("wiola_ru.qm")));
    EXPECT_EQ(localized.select("ru"), LanguageError::catalog);
    EXPECT_EQ(localized.active(), "en");
}

TEST_F(LocalizationTest, FailedMenuSelectionReportsTheFailureAndKeepsThePreviousCheck)
{
    QSettings blocked{directory.path(), QSettings::IniFormat};
    auto localization = std::make_shared<Localization>(blocked, QStringList{"en"});
    QMenu view;
    LanguageError failure{LanguageError::none};
    add_language_menu(view, localization, [&](LanguageError error) { failure = error; });
    auto* menu = view.findChild<QMenu*>("languageMenu");
    ASSERT_NE(menu, nullptr);

    for (auto* choice : menu->actions())
        if (choice->data().toString() == "ru")
            choice->trigger();

    EXPECT_EQ(failure, LanguageError::settings);
    EXPECT_EQ(localization->active(), "en");
    EXPECT_TRUE(menu->actions().front()->isChecked());
}

TEST(TranslationBinding, InitialRenderingMayDeleteTheReceiverWithoutLeavingAConnection)
{
    auto* owner = new QObject;
    Text::on_change(*owner, [&owner] { delete std::exchange(owner, nullptr); });

    EXPECT_EQ(owner, nullptr);
}

TEST(TranslationBinding, RenderingMayDeleteItsTargetBeforeTheSetterRuns)
{
    auto* label = new QLabel;
    Text::bind(*label, &QLabel::setText, [&label] {
        delete std::exchange(label, nullptr);
        return QString{};
    });

    EXPECT_EQ(label, nullptr);
}

TEST_F(LocalizationTest, FailedWriteRestoresAnExistingPreferenceWithoutInstallingTheCandidate)
{
    const auto parent = directory.filePath("preferences");
    const auto backup = directory.filePath("original-preferences");
    ASSERT_TRUE(QDir{}.mkpath(parent));
    QSettings stored{parent + "/settings.ini", QSettings::IniFormat};
    stored.setValue("interface/language", "en");
    stored.sync();
    Localization localization{stored, {"en"}};
    ASSERT_TRUE(QDir{}.rename(parent, backup));
    QFile obstruction{parent};
    ASSERT_TRUE(obstruction.open(QIODevice::WriteOnly));
    obstruction.close();
    auto restore = qScopeGuard([&] {
        QFile::remove(parent);
        QDir{}.rename(backup, parent);
    });

    EXPECT_EQ(localization.select("ru"), LanguageError::settings);
    EXPECT_EQ(localization.active(), "en");
    EXPECT_EQ(localization.requested(), "en");

    ASSERT_TRUE(QFile::remove(parent));
    ASSERT_TRUE(QDir{}.rename(backup, parent));
    restore.dismiss();
    EXPECT_EQ(localization.select("ru"), LanguageError::none);
    EXPECT_EQ(localization.active(), "ru");
}

TEST_F(LocalizationTest, ReadOnlyPreferencesRetainTheirPreviousValueAndCanBeRetried)
{
    settings.setValue("interface/language", "en");
    settings.sync();
    Localization localization{settings, {"en"}};
    const auto original = QFile::permissions(directory.path());
    auto restore = qScopeGuard([&] { QFile::setPermissions(directory.path(), original); });
    ASSERT_TRUE(QFile::setPermissions(directory.path(),
        QFileDevice::ReadOwner | QFileDevice::ExeOwner));

    EXPECT_EQ(localization.select("ru"), LanguageError::settings);
    EXPECT_EQ(localization.active(), "en");
    EXPECT_EQ(localization.requested(), "en");

    ASSERT_TRUE(QFile::setPermissions(directory.path(), original));
    restore.dismiss();
    EXPECT_EQ(localization.select("ru"), LanguageError::none);
}

QStringList placeholders(const QString& text)
{
    QStringList result;
    const QRegularExpression expression{"%n|%[1-9][0-9]*"};
    auto match = expression.globalMatch(text);

    while (match.hasNext())
        result.push_back(match.next().captured());

    result.sort();

    return result;
}

TEST(TranslationCatalogs, EveryMessageIsCompleteAndPreservesSubstitutionArguments)
{
    const QDir directory{":/wiola/catalog-tests"};
    const auto catalogs = directory.entryList({"*.ts"}, QDir::Files);
    ASSERT_GE(catalogs.size(), 2);

    for (const auto& name : catalogs) {
        SCOPED_TRACE(name.toStdString());
        QFile file{directory.filePath(name)};
        ASSERT_TRUE(file.open(QIODevice::ReadOnly));
        QTranslator compiled;
        ASSERT_TRUE(compiled.load(":/wiola/i18n/" + QFileInfo{name}.completeBaseName() + ".qm"));
        QXmlStreamReader xml{&file};
        QString source, language, context;
        QStringList forms;
        bool numerus{};

        while (!xml.atEnd()) {
            xml.readNext();

            if (xml.isStartElement()) {
                if (xml.name() == u"TS")
                    language = xml.attributes().value("language").toString();
                else if (xml.name() == u"name")
                    context = xml.readElementText();
                else if (xml.name() == u"message") {
                    numerus = xml.attributes().value("numerus") == u"yes";
                    source.clear();
                    forms.clear();
                } else if (xml.name() == u"source")
                    source = xml.readElementText();
                else if (xml.name() == u"translation") {
                    EXPECT_FALSE(xml.attributes().hasAttribute("type")) << name.toStdString();

                    if (!numerus)
                        forms.push_back(xml.readElementText());
                } else if (xml.name() == u"numerusform")
                    forms.push_back(xml.readElementText());
            } else if (xml.isEndElement() && xml.name() == u"message") {
                ASSERT_FALSE(forms.empty()) << source.toStdString();

                if (numerus && language == "ru")
                    EXPECT_EQ(forms.size(), 3) << source.toStdString();

                if (numerus && language == "en")
                    EXPECT_EQ(forms.size(), 2) << source.toStdString();

                for (const auto& form : forms) {
                    EXPECT_FALSE(form.isEmpty()) << source.toStdString();
                    EXPECT_EQ(placeholders(form), placeholders(source)) << source.toStdString();
                }

                if (numerus) {
                    QSet<QString> used;
                    const auto category = context.toUtf8();
                    const auto key = source.toUtf8();

                    for (int count = 0; count <= 200; ++count) {
                        const auto translated = compiled.translate(category.constData(),
                            key.constData(), nullptr, count);
                        EXPECT_TRUE(forms.contains(translated))
                            << name.toStdString() << ": " << source.toStdString() << ": " << count;
                        used.insert(translated);
                    }

                    EXPECT_EQ(used, QSet<QString>(forms.begin(), forms.end()))
                        << name.toStdString() << ": " << source.toStdString();
                }
            }
        }

        EXPECT_FALSE(xml.hasError()) << xml.errorString().toStdString();
    }
}

} // namespace

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    ::testing::InitGoogleTest(&argc, argv);
    QApplication app{argc, argv};

    return RUN_ALL_TESTS();
}
