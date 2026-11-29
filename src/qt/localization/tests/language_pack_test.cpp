/**
 * @file
 * @brief Language pack installation, authoring, replacement and user-interface contracts.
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
#include <qt/localization/language_pack_store.hpp>
#include <qt/localization/localization.hpp>
#include <qt/localization/text.hpp>
#include <qt/widgets/tests/support/gui_interaction.hpp>
#include <qt/widgets/tests/support/modal_answer.hpp>

#include <QFile>
#include <QFileDialog>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QXmlStreamReader>

#include <algorithm>
#include <functional>
#include <variant>

namespace {

using namespace wiola::gui;

class PackDialogs final : public LanguagePackDialogs {
public:
    QString import_file(QWidget&) override
    {
        if (prompted)
            prompted();

        return source;
    }

    QString export_file(QWidget&) override { return destination; }

    bool confirm_remove(QWidget&, const QString&) override
    {
        if (removing)
            removing();

        return confirmed;
    }

    void show_error(QWidget&, LanguageError error) override { errors.push_back(error); }

    QString source, destination;
    bool confirmed{};
    std::function<void()> prompted, removing;
    std::vector<LanguageError> errors;
};

class LanguagePackTest : public wiola::testing::GuiInteraction {
protected:
    QString fixture(const QString& name, const QString& filename)
    {
        const auto destination = data_.filePath(filename);
        EXPECT_TRUE(QFile::copy(":/wiola/pack-tests/" + name + ".qm", destination));

        return destination;
    }

    std::shared_ptr<Localization> language(const QString& settings_path = {})
    {
        const QSettings settings{settings_path.isEmpty() ? data_.filePath("settings.ini")
                                                         : settings_path,
            QSettings::IniFormat};

        return std::make_shared<Localization>(settings, QStringList{"en"}, ":/wiola/i18n",
            data_.filePath("packs"));
    }

    static QByteArray contents(const QString& path)
    {
        QFile file{path};

        if (!file.open(QIODevice::ReadOnly))
            return {};

        return file.readAll();
    }

    static LanguageCatalog installed(const LanguagePackResult& result)
    {
        EXPECT_TRUE(std::holds_alternative<LanguageCatalog>(result));
        return std::get<LanguageCatalog>(result);
    }
};

TEST_F(LanguagePackTest, ImportPreservesItsSourceAndAllowsSeveralVariantsOfOneLocale)
{
    LanguagePackStore store{data_.filePath("packs")};
    const auto first = fixture("custom_ru", "Русский - Аня.qm");
    const auto second = fixture("custom_ru", "Русский - Миша.qm");
    const auto before = contents(first);
    const auto a = installed(store.install(first));
    const auto b = installed(store.install(second));

    EXPECT_EQ(a.code, "ru");
    EXPECT_TRUE(a.installed());
    EXPECT_NE(a.key(), b.key());
    EXPECT_TRUE(a.native_name.contains("Аня"));
    EXPECT_EQ(store.catalogs().size(), 2);
    EXPECT_EQ(contents(first), before);
    EXPECT_EQ(contents(a.resource), before);
    EXPECT_EQ(std::get<LanguageError>(store.install(first)), LanguageError::duplicate);
    EXPECT_EQ(store.remove(a.key()), LanguageError::none);
    EXPECT_EQ(store.catalogs().size(), 1);
    EXPECT_TRUE(QFile::exists(first));
}

TEST_F(LanguagePackTest, RejectsInvalidOversizedAndUnmanagedFilesWithoutCreatingPacks)
{
    LanguagePackStore store{data_.filePath("packs")};
    EXPECT_EQ(std::get<LanguageError>(store.install(data_.filePath("absent.qm"))),
        LanguageError::io);
    for (const auto& name : {"unsupported", "no_locale"}) {
        const auto source = fixture(name, QString{name} + ".qm");
        EXPECT_EQ(std::get<LanguageError>(store.install(source)), LanguageError::catalog);
    }
    QFile broken{data_.filePath("broken.qm")};
    ASSERT_TRUE(broken.open(QIODevice::WriteOnly));
    broken.write("not a catalog");
    broken.close();
    EXPECT_EQ(std::get<LanguageError>(store.install(broken.fileName())), LanguageError::catalog);
    ASSERT_TRUE(broken.open(QIODevice::WriteOnly));
    ASSERT_TRUE(broken.resize(max_language_catalog_bytes + 1));
    broken.close();
    EXPECT_EQ(std::get<LanguageError>(store.install(broken.fileName())), LanguageError::too_large);

    for (const auto& id :
        {"ru", "user:", "user:../outside.qm", "user:..\\outside.qm", "user:pack.ts"})
        EXPECT_EQ(store.remove(id), LanguageError::not_installed);
    EXPECT_EQ(store.remove("user:absent.qm"), LanguageError::io);
    EXPECT_TRUE(store.catalogs().empty());
}

TEST_F(LanguagePackTest, ReplacementKeepsItsIdentityAndRejectsDifferentLocalesAndInvalidUpdates)
{
    LanguagePackStore store{data_.filePath("packs")};
    const auto first = installed(store.install(fixture("custom_ru", "Mine.qm")));
    const auto before = contents(first.resource);
    EXPECT_EQ(std::get<LanguageError>(store.install(fixture("custom_fr", "French.qm"),
                  first.key())),
        LanguageError::language_mismatch);
    EXPECT_EQ(contents(first.resource), before);
    const auto updated = fixture("updated_ru", "New version.qm");
    EXPECT_EQ(std::get<LanguageError>(store.install(updated, "ru")), LanguageError::not_installed);
    EXPECT_EQ(std::get<LanguageError>(store.install(updated, "user:gone.qm")),
        LanguageError::not_installed);
    const auto replacement = installed(store.install(updated, first.key()));
    EXPECT_EQ(replacement.key(), first.key());
    EXPECT_EQ(replacement.resource, first.resource);
    EXPECT_EQ(contents(replacement.resource), contents(updated));
    EXPECT_EQ(store.catalogs().size(), 1);
}

TEST_F(LanguagePackTest, FilesystemFailuresAndSymbolicLinksNeverReplaceAnExistingPack)
{
    LanguagePackStore store{data_.filePath("packs")};
    const auto first = installed(store.install(fixture("custom_ru", "Mine.qm")));
    const auto original = contents(first.resource);
    const auto updated = fixture("updated_ru", "Update.qm");
    const auto backup = data_.filePath("retained-packs");
    ASSERT_TRUE(QDir{}.rename(store.directory(), backup));
    QFile obstruction{store.directory()};
    ASSERT_TRUE(obstruction.open(QIODevice::WriteOnly));
    obstruction.close();
    EXPECT_EQ(std::get<LanguageError>(store.install(updated)), LanguageError::io);
    ASSERT_TRUE(QFile::remove(store.directory()));
    ASSERT_TRUE(QDir{}.rename(backup, store.directory()));
    EXPECT_EQ(contents(first.resource), original);

#ifndef Q_OS_WIN
    const auto link = QDir{store.directory()}.filePath("Linked.qm");
    ASSERT_TRUE(QFile::link(first.resource, link));
    EXPECT_EQ(store.catalogs().size(), 1);
    EXPECT_EQ(store.remove("user:Linked.qm"), LanguageError::io);
    EXPECT_EQ(std::get<LanguageError>(store.install(updated, "user:Linked.qm")), LanguageError::io);
#endif
    QFile bad{QDir{store.directory()}.filePath("Bad.qm")};
    ASSERT_TRUE(bad.open(QIODevice::WriteOnly));
    bad.write("bad");
    bad.close();
    EXPECT_EQ(store.catalogs().size(), 1);
}

TEST_F(LanguagePackTest, SelectedSameLocaleVariantsReloadImmediatelyAndRestoreAcrossSessions)
{
    const auto first = fixture("custom_ru", "Mine.qm");
    QString selected;
    {
        auto session = language();
        QLabel label;
        Text::bind(label, &QLabel::setText, [] { return Text::tr("Language"); });
        const auto custom = installed(session->install_pack(first));
        selected = custom.key();
        ASSERT_EQ(session->select("ru"), LanguageError::none);
        ASSERT_EQ(session->select(selected), LanguageError::none);
        QCoreApplication::processEvents();
        EXPECT_EQ(label.text(), "Речь");
        EXPECT_EQ(session->active(), "ru");
        EXPECT_EQ(session->requested(), selected);
        EXPECT_EQ(Text::tr("Title"), "Title");
        EXPECT_EQ(Text::tr("%n tracks", nullptr, 1), "1 track");
        EXPECT_EQ(Text::tr("%n tracks", nullptr, 2), "2 tracks");
        const auto updated = fixture("updated_ru", "Updated.qm");
        static_cast<void>(installed(session->install_pack(updated, session->requested())));
        QCoreApplication::processEvents();
        EXPECT_EQ(label.text(), "Языки");
        EXPECT_EQ(session->requested(), selected);
    }
    {
        auto restored = language();
        EXPECT_EQ(restored->requested(), selected);
        EXPECT_EQ(Text::tr("Language"), "Языки");
        ASSERT_EQ(restored->remove_pack(restored->requested()), LanguageError::none);
        EXPECT_EQ(restored->requested(), "ru");
        EXPECT_EQ(Text::tr("Language"), "Язык");
        EXPECT_EQ(restored->remove_pack("ru"), LanguageError::not_installed);
    }
    auto restored = language();
    EXPECT_EQ(restored->requested(), "ru");
}

TEST_F(LanguagePackTest, MissingSelectedPackFallsBackToEnglishAndSystemPrefersBundledCatalogs)
{
    QString selected, location;
    {
        auto session = language();
        const auto custom = installed(session->install_pack(fixture("custom_fr", "French.qm")));
        selected = custom.key();
        location = custom.resource;
        ASSERT_EQ(session->select(selected), LanguageError::none);
        EXPECT_EQ(Text::tr("Language"), "Langue");
    }
    ASSERT_TRUE(QFile::remove(location));
    auto restored = language();
    EXPECT_EQ(restored->requested(), "en");
    EXPECT_EQ(Text::tr("Language"), "Language");
    EXPECT_EQ(restored->select(selected), LanguageError::unsupported);
}

TEST_F(LanguagePackTest, FailedFallbackSaveDoesNotRemoveTheSelectedPack)
{
    const auto file = data_.filePath("settings.ini");
    auto session = language(file);
    const auto custom = installed(session->install_pack(fixture("custom_ru", "Mine.qm")));
    ASSERT_EQ(session->select(custom.key()), LanguageError::none);
    ASSERT_TRUE(QFile::remove(file));
    ASSERT_TRUE(QDir{}.mkpath(file));
    EXPECT_EQ(session->remove_pack(custom.key()), LanguageError::settings);
    EXPECT_EQ(session->requested(), custom.key());
    EXPECT_EQ(Text::tr("Language"), "Речь");
    EXPECT_TRUE(QFile::exists(custom.resource));
}

TEST_F(LanguagePackTest, ExportsCompleteEditableSourceWithoutATargetLanguageOrExistingTranslations)
{
    auto session = language();
    const auto path = data_.filePath("My translation.ts");
    ASSERT_EQ(session->export_template(path), LanguageError::none);
    QXmlStreamReader xml{contents(path)};
    int messages{};
    bool language_context{}, language_source{}, plural{};
    while (!xml.atEnd()) {
        xml.readNext();
        if (!xml.isStartElement())
            continue;
        if (xml.name() == u"TS") {
            EXPECT_EQ(xml.attributes().value("sourcelanguage"), u"en");
            EXPECT_FALSE(xml.attributes().hasAttribute("language"));
        } else if (xml.name() == u"name")
            language_context = xml.readElementText() == "wiola::gui::Text";
        else if (xml.name() == u"message") {
            ++messages;
            plural |= xml.attributes().value("numerus") == u"yes";
        } else if (xml.name() == u"source")
            language_source |= language_context && xml.readElementText() == "Language";
        else if (xml.name() == u"translation")
            EXPECT_TRUE(
                xml.readElementText(QXmlStreamReader::IncludeChildElements).trimmed().isEmpty()
            );
    }
    EXPECT_FALSE(xml.hasError());
    EXPECT_GT(messages, 400);
    EXPECT_TRUE(language_source);
    EXPECT_TRUE(plural);
    EXPECT_EQ(session->export_template(data_.path()), LanguageError::io);
}

TEST_F(LanguagePackTest, MenuImportsReplacesExportsAndRemovesPacksWithoutRestarting)
{
    auto session = language();
    auto dialogs = std::make_shared<PackDialogs>();
    QMenu view;
    add_language_menu(view, session, [](LanguageError) { ADD_FAILURE(); }, dialogs);
    auto* menu = view.findChild<QMenu*>("languageMenu");
    ASSERT_NE(menu, nullptr);
    auto* import = menu->findChild<QAction*>("importLanguagePack");
    auto* replace = menu->findChild<QAction*>("replaceLanguagePack");
    auto* remove = menu->findChild<QAction*>("removeLanguagePack");
    auto* export_template = menu->findChild<QAction*>("exportLanguageTemplate");
    ASSERT_NE(import, nullptr);
    EXPECT_FALSE(replace->isEnabled());
    EXPECT_FALSE(remove->isEnabled());
    import->trigger();
    EXPECT_TRUE(session->requested().isEmpty());

    dialogs->source = fixture("custom_ru", "Mine.qm");
    import->trigger();
    EXPECT_EQ(Text::tr("Language"), "Речь");
    EXPECT_TRUE(replace->isEnabled());
    EXPECT_TRUE(remove->isEnabled());
    const auto id = session->requested();
    import->trigger();
    EXPECT_EQ(dialogs->errors.back(), LanguageError::duplicate);
    dialogs->source.clear();
    replace->trigger();
    dialogs->source = fixture("updated_ru", "New.qm");
    replace->trigger();
    EXPECT_EQ(session->requested(), id);
    EXPECT_EQ(Text::tr("Language"), "Языки");
    dialogs->source = fixture("custom_fr", "French.qm");
    replace->trigger();
    EXPECT_EQ(dialogs->errors.back(), LanguageError::language_mismatch);

    export_template->trigger();
    dialogs->destination = data_.path();
    export_template->trigger();
    EXPECT_EQ(dialogs->errors.back(), LanguageError::io);
    dialogs->destination = data_.filePath("template.ts");
    export_template->trigger();
    EXPECT_TRUE(contents(dialogs->destination).contains("wiola::gui::Text"));

    remove->trigger();
    EXPECT_EQ(session->requested(), id);
    dialogs->confirmed = true;
    remove->trigger();
    EXPECT_EQ(session->requested(), "ru");
    EXPECT_FALSE(remove->isEnabled());
    EXPECT_FALSE(replace->isEnabled());
}

TEST_F(LanguagePackTest, MenuMayDisappearDuringAnImportPromptWithoutRetainingItsOwner)
{
    auto session = language();
    auto dialogs = std::make_shared<PackDialogs>();
    auto* view = new QMenu;
    add_language_menu(*view, session, [](LanguageError) { ADD_FAILURE(); }, dialogs);
    auto* import = view->findChild<QAction*>("importLanguagePack");
    ASSERT_NE(import, nullptr);
    dialogs->source = fixture("custom_ru", "Mine.qm");
    dialogs->prompted = [&] {
        delete std::exchange(view, nullptr);
    };
    import->trigger();
    EXPECT_EQ(view, nullptr);
    EXPECT_TRUE(session->requested().isEmpty());
}

TEST_F(LanguagePackTest, MenuReportsFailedPreferenceWritesAndRemovalWithoutLosingInstalledData)
{
    auto session = language(data_.path());
    const auto bundled = session->catalogs().size();
    auto dialogs = std::make_shared<PackDialogs>();
    QMenu view;
    LanguageError failure{};
    add_language_menu(view, session, [&](LanguageError error) { failure = error; }, dialogs);
    dialogs->source = fixture("custom_ru", "Mine.qm");
    view.findChild<QAction*>("importLanguagePack")->trigger();
    EXPECT_EQ(failure, LanguageError::settings);
    EXPECT_TRUE(session->requested().isEmpty());
    EXPECT_EQ(session->catalogs().size(), bundled + 1);
}

TEST_F(LanguagePackTest, ExternalChangesDuringReplacementRetainTheAlreadyInstalledTranslator)
{
    auto session = language();
    const auto pack = installed(session->install_pack(fixture("custom_ru", "Mine.qm")));
    ASSERT_EQ(session->select(pack.key()), LanguageError::none);
    QObject::connect(session.get(), &Localization::catalogs_changed, session.get(),
        [&] { EXPECT_TRUE(QFile::remove(pack.resource)); });
    const auto result = session->install_pack(fixture("updated_ru", "Updated.qm"), pack.key());
    ASSERT_TRUE(std::holds_alternative<LanguageError>(result));
    EXPECT_EQ(std::get<LanguageError>(result), LanguageError::catalog);
    EXPECT_EQ(Text::tr("Language"), "Речь");
}

TEST_F(LanguagePackTest, RemovingForeignAndUnselectedCatalogsPreservesAnExplicitEnglishChoice)
{
    auto session = language();
    const auto pack = installed(session->install_pack(fixture("custom_fr", "French.qm")));
    ASSERT_EQ(session->select(pack.key()), LanguageError::none);
    EXPECT_EQ(session->remove_pack(pack.key()), LanguageError::none);
    EXPECT_EQ(session->requested(), resolve_language("fr", language_catalogs(":/wiola/i18n"), {}));
    ASSERT_EQ(session->select("en"), LanguageError::none);
    const auto other = installed(session->install_pack(fixture("custom_fr", "Other.qm")));
    EXPECT_EQ(session->remove_pack(other.key()), LanguageError::none);
    EXPECT_EQ(session->requested(), "en");
    EXPECT_EQ(std::get<LanguageError>(read_language_catalog(data_.path())), LanguageError::io);
    LanguagePackStore store{session->pack_directory()};
    EXPECT_EQ(std::get<LanguageError>(store.install(fixture("custom_ru", "Wrong extension.txt"))),
        LanguageError::not_installed);
}

TEST_F(LanguagePackTest, FailedMenuRemovalExplainsTheErrorAndKeepsAUsableFallback)
{
    auto session = language();
    auto dialogs = std::make_shared<PackDialogs>();
    QMenu view;
    add_language_menu(view, session, [](LanguageError) { ADD_FAILURE(); }, dialogs);
    const auto pack = installed(session->install_pack(fixture("custom_ru", "Mine.qm")));
    ASSERT_EQ(session->select(pack.key()), LanguageError::none);
    dialogs->confirmed = true;
    dialogs->removing = [&] {
        EXPECT_TRUE(QFile::remove(pack.resource));
    };
    view.findChild<QAction*>("removeLanguagePack")->trigger();
    ASSERT_FALSE(dialogs->errors.empty());
    EXPECT_EQ(dialogs->errors.back(), LanguageError::io);
    EXPECT_EQ(session->requested(), "ru");
    EXPECT_EQ(Text::tr("Language"), "Язык");
}

TEST_F(LanguagePackTest, SystemResolvedInstalledPacksReloadAndFallBackWhenRemoved)
{
    const QSettings settings{data_.filePath("system.ini"), QSettings::IniFormat};
    const auto bundle = data_.filePath("source-only");
    ASSERT_TRUE(QDir{}.mkpath(bundle));
    ASSERT_TRUE(QFile::copy(":/wiola/i18n/wiola_en.qm", QDir{bundle}.filePath("wiola_en.qm")));
    Localization session{settings, {"fr-FR"}, bundle, data_.filePath("packs")};
    const auto pack = installed(session.install_pack(fixture("custom_fr", "French.qm")));

    ASSERT_EQ(session.select({}), LanguageError::none);
    EXPECT_TRUE(session.requested().isEmpty());
    EXPECT_EQ(Text::tr("Language"), "Langue");

    static_cast<void>(installed(session.install_pack(fixture("updated_fr", "Update.qm"),
        pack.key())));
    EXPECT_TRUE(session.requested().isEmpty());
    EXPECT_EQ(Text::tr("Language"), "Langues");
    EXPECT_EQ(session.active(), "fr_FR");

    EXPECT_EQ(session.remove_pack(pack.key()), LanguageError::none);
    EXPECT_EQ(session.requested(), "en");
    EXPECT_EQ(Text::tr("Language"), "Language");
}

TEST_F(LanguagePackTest, NativeDialogsImportExportConfirmRemovalAndExplainUnreadablePacks)
{
#ifdef WIOLA_TEST_TSAN
    GTEST_SKIP() << "Native pickers use the same uninstrumented QtGui backing store as the "
                    "existing picker contracts";
#endif
    const bool previous = QApplication::testAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    auto restore =
        qScopeGuard([&] { QApplication::setAttribute(Qt::AA_DontUseNativeDialogs, previous); });
    auto session = language();
    QMenu view;
    add_language_menu(view, session, [](LanguageError) { ADD_FAILURE(); });
    const auto file = fixture("custom_fr", "French.qm");
    auto* import = view.findChild<QAction*>("importLanguagePack");
    auto* export_template = view.findChild<QAction*>("exportLanguageTemplate");
    auto* remove = view.findChild<QAction*>("removeLanguagePack");
    ASSERT_NE(import, nullptr);
    const auto choose = [](QFileDialog& picker, const QString& path) {
        if (auto* focused = QApplication::focusWidget())
            focused->clearFocus();
        picker.selectFile(path);
        static_cast<QDialog&>(picker).accept();
    };
    {
        wiola::testing::ModalAnswer<QFileDialog> answer{
            [&](auto& picker) { choose(picker, file); }};
        import->trigger();
    }
    EXPECT_EQ(session->active(), "fr");
    const auto destination = data_.filePath("Export.ts");
    {
        wiola::testing::ModalAnswer<QFileDialog> answer{
            [&](auto& picker) { choose(picker, destination); }};
        export_template->trigger();
    }
    EXPECT_TRUE(QFile::exists(destination));
    {
        wiola::testing::ModalAnswer<QMessageBox> answer{
            [](auto& message) { message.button(QMessageBox::Yes)->click(); }};
        remove->trigger();
    }
    EXPECT_EQ(session->requested(), resolve_language("fr", language_catalogs(":/wiola/i18n"), {}));
    QFile invalid{data_.filePath("Invalid.qm")};
    ASSERT_TRUE(invalid.open(QIODevice::WriteOnly));
    invalid.write("invalid");
    invalid.close();
    {
        wiola::testing::ModalAnswer<QFileDialog> file_answer{
            [&](auto& picker) { choose(picker, invalid.fileName()); }};
        wiola::testing::ModalAnswer<QMessageBox> error_answer{[](auto& message) {
            EXPECT_FALSE(message.text().isEmpty());
            message.accept();
        }};
        import->trigger();
    }
}

TEST_F(LanguagePackTest, StaleRemovalRequestsCannotRemoveBundledLanguagesOrOpenAPrompt)
{
    auto session = language();
    const auto bundled = session->catalogs().size();
    auto dialogs = std::make_shared<PackDialogs>();
    QMenu view;
    add_language_menu(view, session, [](LanguageError) { ADD_FAILURE(); }, dialogs);
    ASSERT_EQ(session->select("en"), LanguageError::none);
    auto* remove = view.findChild<QAction*>("removeLanguagePack");
    ASSERT_NE(remove, nullptr);
    EXPECT_FALSE(remove->isEnabled());
    dialogs->removing = [] {
        ADD_FAILURE() << "A stale removal must not open a prompt";
    };

    ASSERT_TRUE(QMetaObject::invokeMethod(remove, "triggered", Qt::DirectConnection,
        Q_ARG(bool, false)));

    EXPECT_TRUE(dialogs->errors.empty());
    EXPECT_EQ(session->requested(), "en");
    EXPECT_EQ(session->catalogs().size(), bundled);
}

TEST(LanguagePackErrors, ExplainsRecoveryForEveryOperationFailure)
{
    for (const auto error : {LanguageError::catalog, LanguageError::too_large,
             LanguageError::duplicate, LanguageError::not_installed,
             LanguageError::language_mismatch, LanguageError::settings, LanguageError::io})
        EXPECT_FALSE(language_pack_error_message(error).isEmpty());
}

} // namespace

int main(int argc, char** argv)
{
    return wiola::testing::run_gui_tests(argc, argv);
}
