/**
 * @file
 * @brief Live translation without playback, selection or draft replacement.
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

#include <fakes/output.hpp>
#include <fixtures/wav.hpp>
#include <qt/application/playback/playback_preferences.hpp>
#include <qt/localization/localization.hpp>
#include <qt/localization/text.hpp>
#include <qt/widgets/appearance/theme_editor.hpp>
#include <qt/widgets/documents/now_playing_document.hpp>
#include <qt/widgets/documents/saved_playlist_document.hpp>
#include <qt/widgets/layout/classic_layout.hpp>
#include <qt/widgets/layout/editor/layout_editor_dialog.hpp>
#include <qt/widgets/layout/layout_session.hpp>
#include <qt/widgets/metadata/metadata_edit_presentation.hpp>
#include <qt/widgets/metadata/track_inspector.hpp>
#include <qt/widgets/shell/document_command_router.hpp>
#include <qt/widgets/shell/document_host.hpp>
#include <qt/widgets/shell/main_window.hpp>
#include <qt/widgets/shell/player_actions.hpp>
#include <qt/widgets/tests/support/gui_interaction.hpp>
#include <qt/widgets/tests/support/player_dialogs.hpp>
#include <qt/widgets/tracks/tag_filter_panel.hpp>
#include <qt/widgets/tracks/track_browser.hpp>
#include <wiola/media/codecs/ffmpeg/composition.hpp>
#include <wiola/media/local/resource.hpp>
#include <wiola/qt/paths.hpp>

#include <QActionGroup>
#include <QApplication>
#include <QColorDialog>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPersistentModelIndex>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTimer>
#include <QTreeWidget>
#include <gtest/gtest.h>

namespace {

using namespace wiola;
using namespace wiola::gui;

class LanguageSwitchTest : public wiola::testing::GuiInteraction {
protected:
    std::shared_ptr<Localization> localization()
    {
        const QSettings settings{data_.filePath("language.ini"), QSettings::IniFormat};
        return std::make_shared<Localization>(settings, QStringList{"en"});
    }
};

TEST_F(LanguageSwitchTest, WindowRetainsPlaybackSelectionUserNamesAndUnsavedMetadata)
{
    auto language = localization();
    const auto root = platform::qt::QtPathAdapter::from_qt(data_.path());
    const auto first = wiola::testing::write_wav("первый.wav", wiola::testing::source_rate, root);
    const auto second = wiola::testing::write_wav("второй.wav", wiola::testing::source_rate, root);
    app::PlaybackService playback{wiola::testing::passive_output, codec::ffmpeg::make_provider()};
    app::LibrarySession library{codec::ffmpeg::make_provider()};
    app::PlaybackPreferences preferences{playback};
    const auto playlist = library.playlists().create("Любимое").id;
    library::RepositoryTransaction seed{library.repository(), library.persistence()};

    for (const auto& file : {first, second}) {
        library::TrackRecord track;
        track.id = library.media_at(file);
        track.locations = {file};
        track.embedded.title = "Мой трек";
        track.embedded.artist = "Исполнитель пользователя";
        ASSERT_TRUE(library.repository().put_track(track));
        ASSERT_TRUE(library.repository().append_track(playlist, track.id));
    }

    ASSERT_TRUE(seed.commit());
    static_cast<void>(playback.open({media::local_resource(first), media::local_resource(second)}));
    ASSERT_TRUE(wiola::testing::await_gui([&] {
        playback.pump();
        return !playback.reading();
    }));
    ASSERT_EQ(playback.play(), engine::CommandResult::accepted);
    playback.set_repeat(engine::RepeatMode::all);
    playback.shuffle(true);

    MainWindow window{playback, library, preferences, language};
    watch(window);
    auto* host = static_cast<DocumentHost*>(window.findChild<QTabWidget*>("documentTabs"));
    ASSERT_NE(host, nullptr);
    ASSERT_TRUE(host->open_playlist(playlist));
    auto* document = host->registry().playlist(playlist);
    auto& table = document->browser().table();
    table.selectRow(1);
    auto* inspector = static_cast<TrackInspector*>(window.findChild<QWidget*>("trackInspector"));
    ASSERT_NE(inspector, nullptr);
    auto* draft = inspector->findChild<QLineEdit*>("standardTitle");
    ASSERT_NE(draft, nullptr);
    draft->setText("Несохранённый черновик");
    ASSERT_TRUE(inspector->standard_metadata()->retains_draft());

    app::MetadataWriteResult notice;
    notice.stage = app::MetadataWriteStage::complete;
    library.file_write_outcome(notice);

    const auto selected = table.chosen_rows();
    const auto view = table.capture_browser_state();
    const auto layout = window.layout_json();
    auto* central = window.centralWidget();
    const auto current = playback.playlist().current()->id();
    const QPersistentModelIndex retained = table.model()->index(1, title);
    QSignalSpy resets{table.model(), &QAbstractItemModel::modelReset};
    auto* menu = window.findChild<QMenu*>("languageMenu");
    ASSERT_NE(menu, nullptr);
    QAction* russian{};

    for (auto* choice : menu->actions())
        if (choice->data().toString() == "ru")
            russian = choice;

    ASSERT_NE(russian, nullptr);
    russian->trigger();
    ASSERT_TRUE(wiola::testing::await_gui([&] { return menu->title() == "Язык"; }));

    EXPECT_EQ(table.model()->headerData(title, Qt::Horizontal).toString(), "Название");
    EXPECT_EQ(table.model()->index(1, title).data().toString(), "Мой трек");
    EXPECT_EQ(draft->text(), "Несохранённый черновик");
    EXPECT_EQ(inspector->findChild<QLabel*>("metadataFileStatus")->text(),
        "Метаданные сохранены в файл");
    EXPECT_TRUE(inspector->standard_metadata()->retains_draft());
    EXPECT_EQ(inspector->findChild<QPushButton*>("applyStandardMetadata")->text(), "Применить");
    EXPECT_EQ(table.chosen_rows(), selected);
    EXPECT_EQ(table.capture_browser_state().view, view.view);
    EXPECT_TRUE(retained.isValid());
    EXPECT_EQ(resets.count(), 0);
    EXPECT_EQ(window.centralWidget(), central);
    EXPECT_EQ(window.layout_json(), layout);
    EXPECT_EQ(host->currentWidget(), document);
    EXPECT_EQ(library.repository().playlist(playlist)->name, "Любимое");
    EXPECT_TRUE(playback.playing());
    EXPECT_EQ(playback.playlist().current()->id(), current);
    EXPECT_EQ(playback.repeat(), engine::RepeatMode::all);
    EXPECT_TRUE(playback.shuffled());

    ASSERT_EQ(language->select("en"), LanguageError::none);
    ASSERT_TRUE(wiola::testing::await_gui([&] { return menu->title() == "Language"; }));
    EXPECT_EQ(table.model()->headerData(title, Qt::Horizontal).toString(), "Title");
    EXPECT_EQ(draft->text(), "Несохранённый черновик");
    EXPECT_EQ(table.chosen_rows(), selected);
    EXPECT_TRUE(playback.playing());
}

TEST_F(LanguageSwitchTest, CommandStateSurvivesLanguageAndIconChanges)
{
    auto language = localization();
    QWidget styled;
    PlayerActions commands{styled};
    commands.set_playing(true);
    commands.set_repeat(engine::RepeatMode::track);
    commands.set_shuffled(true);
    auto* play = commands.action(PlayerAction::play);
    const auto shortcut = play->shortcut();

    ASSERT_EQ(language->select("ru"), LanguageError::none);
    ASSERT_TRUE(wiola::testing::await_gui([&] { return play->text() == "Пауза"; }));
    commands.reload_icons(styled);
    EXPECT_EQ(play->text(), "Пауза");
    EXPECT_EQ(play->shortcut(), shortcut);
    EXPECT_EQ(commands.action(PlayerAction::repeat)->text(), "Повтор: один");
    EXPECT_TRUE(commands.action(PlayerAction::shuffle)->isChecked());

    commands.set_playing(false);
    commands.reload_icons(styled);
    EXPECT_EQ(play->text(), "Воспроизвести");
    ASSERT_EQ(language->select("en"), LanguageError::none);
    ASSERT_TRUE(wiola::testing::await_gui([&] { return play->text() == "Play"; }));
    EXPECT_EQ(commands.action(PlayerAction::repeat)->text(), "Repeat: one");
    EXPECT_TRUE(commands.action(PlayerAction::shuffle)->isChecked());
}

TEST_F(LanguageSwitchTest, ThemeLayoutAndFilterDraftsStayOwnedByTheirExistingWidgets)
{
    auto language = localization();
    ThemeEditor theme{theme_colors(Theme::dark)};
    LayoutEditorDialog layout{classic_layout_document()};
    TagFilterPanel filters;
    MetadataConflictPanel conflict;
    conflict.show_conflict([] {
        return metadata_edit_message({.state = app::MetadataEditState::conflicted});
    });
    conflict.findChild<QPushButton*>("reviewMetadataConflict")->click();
    watch(conflict);
    watch(theme);
    watch(layout);
    watch(filters);
    filters.show_filters({
        {"Настроение", "Спокойное", library::TagFilterMode::include}
    });
    auto* chip = filters.findChild<QPushButton*>("tagFilterChip");
    ASSERT_NE(chip, nullptr);
    auto* title_field = layout.findChild<QLineEdit*>("layoutComponentTitle");
    ASSERT_NE(title_field, nullptr);
    title_field->setText("Моя панель");
    const auto colors = theme.colors();
    const auto document = write_layout_json(layout.document());
    auto* buttons = theme.findChild<QDialogButtonBox*>();
    ASSERT_NE(buttons, nullptr);

    ASSERT_EQ(language->select("ru"), LanguageError::none);
    ASSERT_TRUE(wiola::testing::await_gui([&] { return theme.windowTitle() == "Настроить тему"; }));
    EXPECT_TRUE(conflict.findChild<QPushButton*>("overwriteMetadataConflict")->isEnabled());
    EXPECT_TRUE(conflict.findChild<QLabel*>("metadataConflictDescription")
            ->text()
            .contains("Текущие значения проверены"));
    EXPECT_EQ(theme.colors(), colors);
    EXPECT_EQ(write_layout_json(layout.document()), document);
    EXPECT_EQ(title_field->text(), "Моя панель");
    EXPECT_EQ(layout.windowTitle(), "Редактор компоновки");
    EXPECT_EQ(filters.findChild<QPushButton*>("tagFilterChip"), chip);
    EXPECT_EQ(chip->text(), "С тегом Настроение: Спокойное ×");
    EXPECT_EQ(buttons->button(QDialogButtonBox::Apply)->text().remove('&'), "Применить");
}

TEST_F(LanguageSwitchTest, EmptyPlaylistMenusAndUntranslatedCustomHeadersRemainUsable)
{
    auto language = localization();
    TrackTableView table;
    TrackTableModel headers{table};
    headers.show_tag_keys({"Мой тег"});
    auto* model = &headers;
    ASSERT_EQ(language->select("ru"), LanguageError::none);
    QCoreApplication::processEvents();

    EXPECT_FALSE(model->headerData(-1, Qt::Horizontal, Qt::DisplayRole).isValid());
    EXPECT_FALSE(
        model->headerData(model->columnCount(), Qt::Horizontal, Qt::DisplayRole).isValid()
    );
    EXPECT_EQ(model->headerData(TrackTableModel::standard_columns, Qt::Horizontal, Qt::DisplayRole)
                  .toString(),
        "Мой тег");

    for (auto* command : table.actions()) {
        if (!command->menu())
            continue;

        ASSERT_TRUE(QMetaObject::invokeMethod(command->menu(), "aboutToShow"));
        ASSERT_EQ(command->menu()->actions().size(), 1);
        EXPECT_FALSE(command->menu()->actions().front()->isEnabled());
        EXPECT_EQ(command->menu()->actions().front()->text(), "Нет доступных плейлистов");
    }

    StandardMetadataEditor editor;
    editor.show_file_status(QString{"Technical diagnostic"});
    EXPECT_EQ(editor.findChild<QLabel*>("metadataFileStatus")->text(), "Technical diagnostic");
}

TEST_F(LanguageSwitchTest, FileApplyFailureRetranslatesFeedbackAndKeepsTheOriginalDraft)
{
    auto language = localization();
    app::PlaybackService playback{wiola::testing::passive_output, codec::ffmpeg::make_provider()};
    app::LibrarySession library{codec::ffmpeg::make_provider()};
    app::PlaybackPreferences preferences{playback};
    MainWindow window{playback, library, preferences, language};
    auto* inspector = static_cast<TrackInspector*>(window.findChild<QWidget*>("trackInspector"));
    ASSERT_NE(inspector, nullptr);
    library::TrackRecord track;
    track.id = {"removed-before-apply"};
    track.embedded.title = "Исходное название";
    inspector->standard_metadata()->show_track(&track);
    inspector->findChild<QLineEdit*>("standardTitle")->setText("Мой черновик");
    auto* save = inspector->findChild<QPushButton*>("saveMetadataToFile");
    ASSERT_TRUE(save->isEnabled());
    save->click();

    ASSERT_EQ(language->select("ru"), LanguageError::none);
    QCoreApplication::processEvents();
    EXPECT_TRUE(inspector->standard_metadata()->retains_draft());
    EXPECT_EQ(inspector->findChild<QLineEdit*>("standardTitle")->text(), "Мой черновик");
    EXPECT_FALSE(inspector->findChild<QLabel*>("standardMetadataStatus")->text().isEmpty());
}

TEST_F(LanguageSwitchTest, WindowReportsPersistenceFailuresWithoutReplacingItsSession)
{
    QSettings blocked{data_.path(), QSettings::IniFormat};
    auto language = std::make_shared<Localization>(blocked, QStringList{"en"});
    app::PlaybackService playback{wiola::testing::passive_output, codec::ffmpeg::make_provider()};
    app::LibrarySession library{codec::ffmpeg::make_provider()};
    app::PlaybackPreferences preferences{playback};
    const QSettings settings{QSettings::IniFormat, QSettings::UserScope, "wiola-player",
        "settings"};
    const auto parent = QFileInfo{settings.fileName()}.dir();
    ASSERT_TRUE(parent.mkpath("."));
    QFile theme_file{parent.filePath("theme.json")};
    ASSERT_TRUE(theme_file.open(QIODevice::WriteOnly));
    ASSERT_GT(theme_file.write("{\"version\":99}"), 0);
    theme_file.close();
    MainWindow window{playback, library, preferences, language};
    auto contains_status = [&](const QString& expected) {
        for (auto* label : window.findChildren<QLabel*>())
            if (label->text() == expected)
                return true;
        return false;
    };
    auto* central = window.centralWidget();
    auto* menu = window.findChild<QMenu*>("languageMenu");
    ASSERT_NE(menu, nullptr);
    for (auto* action : menu->actions())
        if (action->data().toString() == "ru")
            action->trigger();

    EXPECT_TRUE(contains_status(
        "Could not change the interface language; the previous language was retained"
    ));
    EXPECT_EQ(window.centralWidget(), central);
    EXPECT_EQ(language->active(), "en");

    preferences.ui_session().save_failed(app::SessionStateError::io);
    EXPECT_TRUE(contains_status("Could not save view preferences; changes remain pending"));

    const auto workspace =
        library.repository().create_workspace(platform::qt::QtPathAdapter::from_qt(data_.path()));
    library.workspace_changed(workspace);
    EXPECT_TRUE(contains_status("Folder changed; refreshing workspace"));

    for (auto* action : window.findChildren<QAction*>())
        if (action->data().metaType().id() == QMetaType::Int &&
            action->data().toInt() == static_cast<int>(ThemeChoice::dark))
            action->trigger();
    EXPECT_TRUE(contains_status("Could not save the theme; the current theme was retained"));

    for (const auto& [result, expected] : std::vector<std::pair<engine::OpenResult, QString>>{
             {engine::OpenResult::output_unavailable, "audio output is unavailable"},
             {static_cast<engine::OpenResult>(999),   "cannot read that file"      }
    }) {
        app::PlayerPresentation presentation;
        presentation.playback.open_result = result;
        window.update_after_pump(presentation);
        EXPECT_TRUE(contains_status(expected));
    }

    const auto layout_path = parent.filePath("layout.json.bak");
    ASSERT_TRUE(QFile::remove(layout_path) || !QFile::exists(layout_path));
    ASSERT_TRUE(QDir{}.mkpath(layout_path));
    EXPECT_FALSE(window.switch_layout(classic_layout_document()));
    EXPECT_TRUE(contains_status("Could not save or attach this layout"));
    EXPECT_EQ(window.centralWidget(), central);
}

TEST_F(LanguageSwitchTest, ColorPickerUsesTheCurrentLanguageAndAppliesOnlyAnAcceptedColor)
{
    auto language = localization();
    ASSERT_EQ(language->select("ru"), LanguageError::none);
    ThemeEditor theme{theme_colors(Theme::light)};
    watch(theme);
    auto* swatch = theme.findChild<QPushButton*>("themeColor:window");
    ASSERT_NE(swatch, nullptr);
    const QColor chosen{"#f0f0f0"};
    bool visited{};
    QTimer::singleShot(0, &theme, [&] {
        for (auto* dialog : theme.findChildren<QColorDialog*>()) {
            visited = true;
            EXPECT_EQ(dialog->windowTitle(), "Выберите цвет темы");
            dialog->setCurrentColor(chosen);
            dialog->accept();
        }
    });
    swatch->click();
    EXPECT_TRUE(visited);
    EXPECT_EQ(theme.colors().window, chosen);

    auto* apply = theme.findChild<QPushButton*>("applyThemeEdit");
    theme.set_color(ThemeColorRole::text, theme.colors().surface);
    ASSERT_FALSE(apply->isEnabled());
    // The command still validates when invoked by a non-pointer input source.
    ASSERT_TRUE(QMetaObject::invokeMethod(apply, "clicked", Qt::DirectConnection));
    EXPECT_NE(theme.result(), QDialog::Accepted);
}

TEST_F(LanguageSwitchTest, FutureLibraryRejectionsAreTranslatedAndLeaveTheSourceFileUntouched)
{
    auto language = localization();
    ASSERT_EQ(language->select("ru"), LanguageError::none);
    const QByteArray future{"{\"version\":99}"};
    const auto path = data_.filePath("future-library.json");
    QFile file{path};
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    ASSERT_EQ(file.write(future), future.size());
    file.close();
    app::LibrarySession library{platform::qt::QtPathAdapter::from_qt(path),
        codec::ffmpeg::make_provider()};
    QStringList notices;
    QObject::connect(&library, &app::LibrarySession::status_changed, &library,
        [&](const QString& text) { notices.push_back(text); });
    const auto root = platform::qt::QtPathAdapter::from_qt(data_.path());
    const auto media_path =
        wiola::testing::write_wav("learn.wav", wiola::testing::source_rate, root);
    library.request_metadata(media_path);
    ASSERT_TRUE(wiola::testing::await_gui([&] { return !notices.empty(); }));
    EXPECT_EQ(notices.back(), Text::tr("Could not save the learned metadata"));

    const auto workspace = library.repository().create_workspace(root);
    bool finished{};
    QObject::connect(&library, &app::LibrarySession::scan_batch, &library,
        [&](const app::WorkspaceScanBatch& batch) {
            if (batch.workspace == workspace && batch.status != app::WorkspaceScanStatus::running)
                finished = true;
        });
    ASSERT_NE(library.scan_workspace(workspace, {".wav"}), 0);
    ASSERT_TRUE(wiola::testing::await_gui([&] { return finished; }));
    EXPECT_TRUE(notices.contains(Text::tr("Could not save the workspace scan")));

    const auto absent = root / "missing-folder";
    const auto missing = library.repository().create_workspace(absent);
    EXPECT_FALSE(library.watcher().watch(*library.repository().workspace(missing)));
    library.watcher().directories_discovered(missing, {}, true, false);
    EXPECT_TRUE(notices.contains(Text::tr("Folder unavailable; waiting for it to reappear")));
    library.watcher().directories_discovered(workspace, {}, true, false);
    EXPECT_TRUE(notices.contains(
        Text::tr("Automatic folder refresh has partial coverage. Use Rescan to refresh manually.")
    ));
    ASSERT_TRUE(file.open(QIODevice::ReadOnly));
    EXPECT_EQ(file.readAll(), future);
}

TEST_F(LanguageSwitchTest, StartingSavedPlaybackExplainsSkippedUnavailableTracksInRussian)
{
    auto language = localization();
    ASSERT_EQ(language->select("ru"), LanguageError::none);
    app::PlaybackService playback{wiola::testing::passive_output, codec::ffmpeg::make_provider()};
    app::LibrarySession library{codec::ffmpeg::make_provider()};
    app::PlaybackPreferences preferences{playback};
    preferences.bind_library(library);
    const auto playlist = library.playlists().create("Избранное").id;
    const auto root = platform::qt::QtPathAdapter::from_qt(data_.path());
    const auto playable = wiola::testing::write_wav("play.wav", wiola::testing::source_rate, root);
    library::RepositoryTransaction seed{library.repository(), library.persistence()};
    for (const auto& [id, path] : std::vector<std::pair<std::string, std::filesystem::path>>{
             {"present", playable              },
             {"absent",  root / "not-found.wav"}
    }) {
        library::TrackRecord track;
        track.id = {id};
        if (id == "present")
            track.locations = {path};
        track.missing = id == "absent";
        ASSERT_TRUE(library.repository().put_track(track));
        ASSERT_TRUE(library.repository().append_track(playlist, track.id));
    }
    ASSERT_TRUE(seed.commit());
    wiola::testing::ScriptedPlayerDialogs dialogs;
    QString notice;
    DocumentCommandRouter router{library, playback, preferences.queue(), preferences.control(),
        dialogs, [&](const DocumentCommandOutcome& outcome) { notice = outcome.message; }};
    router.play_saved(playlist);
    EXPECT_EQ(notice, Text::tr("%n unavailable track(s) skipped", nullptr, 1));
    ASSERT_EQ(playback.playlist().tracks().size(), 1);
}

TEST_F(LanguageSwitchTest, LayoutFailureMessagesRemainSpecificInBothLanguages)
{
    auto language = localization();
    const auto version = layout_session_error_message(LayoutSessionError::unsupported_version);
    const auto rollback = layout_session_error_message(LayoutSessionError::rollback_failed);
    const auto write = layout_session_error_message(LayoutSessionError::write_failed);
    EXPECT_TRUE(version.contains("newer version"));
    EXPECT_TRUE(rollback.contains("previous saved layout"));
    EXPECT_TRUE(write.contains("save or attach"));

    ASSERT_EQ(language->select("ru"), LanguageError::none);
    EXPECT_NE(layout_session_error_message(LayoutSessionError::unsupported_version), version);
    EXPECT_NE(layout_session_error_message(LayoutSessionError::rollback_failed), rollback);
    EXPECT_NE(layout_session_error_message(LayoutSessionError::write_failed), write);
}

TEST_F(LanguageSwitchTest, EveryBundledLanguageRetainsSelectionDraftsAndTheExistingPlaybackView)
{
    auto language = localization();
    app::PlaybackService playback{wiola::testing::passive_output, codec::ffmpeg::make_provider()};
    app::LibrarySession library{codec::ffmpeg::make_provider()};
    app::PlaybackPreferences preferences{playback};
    const auto root = platform::qt::QtPathAdapter::from_qt(data_.path());
    const auto path = wiola::testing::write_wav("retained.wav", wiola::testing::source_rate, root);
    MainWindow window{playback, library, preferences, language};
    watch(window);
    window.setUpdatesEnabled(false);
    window.open({path});

    ASSERT_TRUE(wiola::testing::await_gui([&] {
        playback.pump();
        window.refresh();
        return playback.loaded();
    }));
    ASSERT_EQ(playback.play(), engine::CommandResult::accepted);

    auto* host = static_cast<DocumentHost*>(window.findChild<QTabWidget*>("documentTabs"));
    ASSERT_NE(host, nullptr);
    auto& table = host->queue().browser().table();
    table.selectRow(0);
    auto* inspector = static_cast<TrackInspector*>(window.findChild<QWidget*>("trackInspector"));
    ASSERT_NE(inspector, nullptr);
    auto* draft = inspector->findChild<QLineEdit*>("standardTitle");
    draft->setText("User draft / Черновик / مسودة");
    const auto selection = table.chosen_rows();
    const QPersistentModelIndex index{table.model()->index(0, title)};
    const auto current = playback.playlist().current()->id();
    auto* central = window.centralWidget();
    const auto layout = window.layout_json();
    const auto catalogs = language->catalogs();
    EXPECT_EQ(catalogs.size(), QDir{":/wiola/i18n"}.entryList({"wiola_*.qm"}, QDir::Files).size());

    for (const auto& catalog : catalogs) {
        SCOPED_TRACE(catalog.code.toStdString());
        ASSERT_EQ(language->select(catalog.key()), LanguageError::none);
        QCoreApplication::processEvents();
        QTranslator expected;
        ASSERT_TRUE(expected.load(catalog.resource));
        const auto header = expected.translate("wiola::gui::Text", "Title");
        EXPECT_EQ(table.model()->headerData(title, Qt::Horizontal).toString(),
            header.isEmpty() ? QString{"Title"} : header);
        EXPECT_EQ(QApplication::layoutDirection(), QLocale{catalog.code}.textDirection());
        EXPECT_EQ(draft->text(), "User draft / Черновик / مسودة");
        EXPECT_EQ(table.chosen_rows(), selection);
        EXPECT_TRUE(index.isValid());
        EXPECT_EQ(window.centralWidget(), central);
        EXPECT_EQ(window.layout_json(), layout);
        EXPECT_TRUE(playback.playing());
        EXPECT_EQ(playback.playlist().current()->id(), current);
    }

    ASSERT_EQ(language->select("en"), LanguageError::none);
    QCoreApplication::processEvents();
    EXPECT_EQ(QApplication::layoutDirection(), Qt::LeftToRight);
}

TEST_F(LanguageSwitchTest, DistributionOmitsUkrainianApplicationAndStandardQtCatalogs)
{
    auto language = localization();
    for (const auto& catalog : language->catalogs())
        EXPECT_NE(QLocale{catalog.code}.language(), QLocale::Ukrainian);

    const QDir qt{":/wiola/i18n/qt"};
    EXPECT_TRUE(qt.entryList({"qtbase_uk*.qm"}, QDir::Files).isEmpty());
}

TEST_F(LanguageSwitchTest, RussianPluralFormsFollowQtRulesAndEnglishRestoresSingular)
{
    auto language = localization();
    ASSERT_EQ(language->select("ru"), LanguageError::none);
    const std::vector<std::pair<int, const char*>> counts{
        {0,   "треков"},
        {1,   "трек"  },
        {2,   "трека" },
        {4,   "трека" },
        {5,   "треков"},
        {11,  "треков"},
        {14,  "треков"},
        {21,  "трек"  },
        {22,  "трека" },
        {25,  "треков"},
        {101, "трек"  },
        {111, "треков"}
    };

    for (const auto& [count, suffix] : counts)
        EXPECT_EQ(Text::tr("%n tracks", nullptr, count),
            QString::number(count) + " " + QString::fromUtf8(suffix));

    ASSERT_EQ(language->select("en"), LanguageError::none);
    EXPECT_EQ(Text::tr("%n tracks", nullptr, 1), "1 track");
    EXPECT_EQ(Text::tr("%n tracks", nullptr, 2), "2 tracks");
}

} // namespace

int main(int argc, char** argv)
{
    return wiola::testing::run_gui_tests(argc, argv);
}
