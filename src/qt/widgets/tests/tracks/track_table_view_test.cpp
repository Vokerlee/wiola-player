/**
 * @file
 * @brief Reusable track table view regression tests.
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

#include <app/library/local_identity.hpp>
#include <fixtures/track_view.hpp>
#include <qt/widgets/tests/support/playlist_drag.hpp>
#include <qt/widgets/tracks/track_reordering.hpp>
#include <qt/widgets/tracks/track_table_view.hpp>
#include <queue/playlist.hpp>
#include <wiola/library/in_memory_repository.hpp>
#include <wiola/media/local/resource.hpp>
#include <wiola/presentation/documents/queue_rows.hpp>

#include <QAction>
#include <QApplication>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFrame>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QKeyEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QScrollBar>
#include <QTest>
#include <QTimer>
#include <gtest/gtest.h>

#include <algorithm>

namespace {

wiola::engine::QueueEntryId id_at(const wiola::engine::QueueView& playlist, std::size_t row)
{
    return playlist.tracks()[row].id();
}

QAction* action(QWidget& widget, const QString& text)
{
    const QList<QAction*> actions{widget.actions()};
    const auto found = std::ranges::find_if(actions,
        [&text](const QAction* candidate) { return candidate->text() == text; });

    return found == actions.end() ? nullptr : *found;
}

TEST(TrackTableView, HiddenStandardColumnKeepsWidthWhenTagSchemaChanges)
{
    wiola::gui::TrackTableView view;
    view.setColumnWidth(2, 231);

    auto* artist = action(*view.horizontalHeader(), "Artist");

    ASSERT_NE(artist, nullptr);

    artist->setChecked(false);

    wiola::app::TagKeyCatalog catalog;
    wiola::library::TrackRecord record;
    record.id = {"one"};
    record.tags = {
        {.id = {"tag"}, .key = "Genre", .value = "Jazz"}
    };
    catalog.upsert(record);
    view.set_tag_catalog(&catalog);

    wiola::library::InMemoryRepository repository;
    view.show_library(repository);

    auto* genre = action(*view.horizontalHeader(), "Tag: Genre");

    ASSERT_NE(genre, nullptr);

    genre->setChecked(true);
    artist->setChecked(true);
    EXPECT_EQ(view.columnWidth(2), 231);
}

TEST(TrackTableView, OffersColumnVisibilityControls)
{
    wiola::gui::TrackTableView view;
    QAction* title = action(*view.horizontalHeader(), "Title");
    QAction* artist = action(*view.horizontalHeader(), "Artist");
    QAction* album = action(*view.horizontalHeader(), "Album");
    QAction* length = action(*view.horizontalHeader(), "Length");

    ASSERT_NE(title, nullptr);
    ASSERT_NE(artist, nullptr);
    ASSERT_NE(album, nullptr);
    ASSERT_NE(length, nullptr);

    title->setChecked(false);
    EXPECT_TRUE(view.isColumnHidden(1));

    title->setChecked(true);
    EXPECT_FALSE(view.isColumnHidden(1));
    EXPECT_EQ(view.contextMenuPolicy(), Qt::ActionsContextMenu);
    EXPECT_EQ(view.horizontalHeader()->contextMenuPolicy(), Qt::ActionsContextMenu);
}

TEST(TrackTableView, ProvidesKeyboardFocusAndContextCommands)
{
    wiola::gui::TrackTableView view;
    wiola::engine::Playlist playlist;
    playlist.set({wiola::media::local_resource("first.wav"),
        wiola::media::local_resource("second.wav")});
    view.show_rows(wiola::gui::queue_rows(playlist.tracks()));
    view.setCurrentIndex(view.model()->index(1, 0));

    EXPECT_EQ(action(view, "Play selected track"), nullptr);

    QAction* remove = action(view, "Remove selected tracks");
    QAction* add_active = action(view, "Add to active playlist");
    QAction* add_to = action(view, "Add to playlist");
    QAction* move_to = action(view, "Move to playlist");

    ASSERT_NE(remove, nullptr);
    ASSERT_NE(add_active, nullptr);
    ASSERT_NE(add_to, nullptr);
    ASSERT_NE(move_to, nullptr);

    std::optional<wiola::engine::QueueEntryId> chosen;
    int removals{0};
    int active_transfers{0};
    int destination_transfers{0};
    int moves{0};

    QObject::connect(&view, &wiola::gui::TrackTableView::row_chosen,
        [&chosen](wiola::gui::TrackRowId id) {
            chosen = std::get<wiola::engine::QueueEntryId>(id);
        });

    QObject::connect(&view, &wiola::gui::TrackTableView::removal_asked,
        [&removals] { ++removals; });

    QObject::connect(&view, &wiola::gui::TrackTableView::transfer_active_asked,
        [&active_transfers] { ++active_transfers; });

    QObject::connect(&view, &wiola::gui::TrackTableView::transfer_destination_asked,
        [&destination_transfers] { ++destination_transfers; });

    QObject::connect(&view, &wiola::gui::TrackTableView::transfer_move_asked,
        [&moves] { ++moves; });

    QKeyEvent enter{QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier};
    QApplication::sendEvent(&view, &enter);
    remove->trigger();
    add_active->trigger();
    add_to->trigger();
    move_to->trigger();

    EXPECT_EQ(chosen, id_at(playlist, 1));
    EXPECT_EQ(removals, 1);
    EXPECT_EQ(active_transfers, 1);
    EXPECT_EQ(destination_transfers, 1);
    EXPECT_EQ(moves, 1);
    EXPECT_EQ(view.focusPolicy(), Qt::StrongFocus);
    EXPECT_EQ(view.accessibleName(), "Track list");
}

TEST(TrackTableView, RestoresSelectionAndKeyboardPositionByTrackIdentity)
{
    wiola::gui::TrackTableView view;
    wiola::engine::Playlist playlist;
    playlist.set({wiola::media::local_resource("first.wav"),
        wiola::media::local_resource("second.wav"), wiola::media::local_resource("third.wav")});
    view.show_rows(wiola::gui::queue_rows(playlist.tracks()));

    view.selectionModel()->select(view.model()->index(0, 0),
        QItemSelectionModel::Select | QItemSelectionModel::Rows);
    view.selectionModel()->select(view.model()->index(2, 0),
        QItemSelectionModel::Select | QItemSelectionModel::Rows);
    view.selectionModel()->setCurrentIndex(view.model()->index(2, 0),
        QItemSelectionModel::NoUpdate);

    std::vector<wiola::engine::QueueEntry> reordered{playlist.tracks().begin(),
        playlist.tracks().end()};
    std::ranges::reverse(reordered);
    view.show_rows(wiola::gui::queue_rows(reordered));

    std::vector<wiola::engine::QueueEntryId> selected =
        wiola::gui::queue_entry_ids(view.chosen_rows());
    std::ranges::sort(selected, {}, &wiola::engine::QueueEntryId::value);

    ASSERT_EQ(selected.size(), 2);
    EXPECT_EQ(selected[0], id_at(playlist, 0));
    EXPECT_EQ(selected[1], id_at(playlist, 2));
    EXPECT_EQ(view.currentIndex().row(), 0);
}

TEST(TrackTableView, AddsTagColumnsWithoutLosingSelectionAndUpdatesTheirValues)
{
    wiola::gui::TrackTableView view;
    wiola::engine::Playlist playlist;
    playlist.set({wiola::media::local_resource("first.wav"),
        wiola::media::local_resource("second.wav")});
    view.show_rows(wiola::gui::queue_rows(playlist.tracks()));
    view.selectionModel()->select(view.model()->index(0, 0),
        QItemSelectionModel::Select | QItemSelectionModel::Rows);

    wiola::library::InMemoryRepository repository;
    wiola::library::TrackRecord record;
    record.id = wiola::app::media_id_for("first.wav");
    record.tags = {
        {.id = wiola::library::TagId{"tag-1"}, .key = "Genre", .value = "Jazz"}
    };
    ASSERT_TRUE(repository.put_track(record));

    view.show_library(repository);

    QAction* genre = action(*view.horizontalHeader(), "Tag: Genre");

    ASSERT_NE(genre, nullptr);

    genre->setChecked(true);
    EXPECT_EQ(view.model()->columnCount(), 6);
    EXPECT_EQ(view.model()->data(view.model()->index(0, 5), Qt::DisplayRole).toString(), "Jazz");
    EXPECT_EQ(wiola::gui::queue_entry_ids(view.chosen_rows()),
        std::vector<wiola::engine::QueueEntryId>{id_at(playlist, 0)});

    record.tags.front().value = "Fusion";
    ++record.metadata_revision;
    ASSERT_TRUE(repository.put_track(record));
    ASSERT_TRUE(repository.add_tag(record.id, "Mood", "Calm").valid());

    view.show_library(repository);

    EXPECT_NE(action(*view.horizontalHeader(), "Tag: Mood"), nullptr);
    EXPECT_EQ(view.model()->data(view.model()->index(0, 5), Qt::DisplayRole).toString(), "Fusion");

    genre = action(*view.horizontalHeader(), "Tag: Genre");
    ASSERT_NE(genre, nullptr);

    genre->setChecked(false);
    EXPECT_EQ(view.model()->columnCount(), 5);
    EXPECT_EQ(wiola::gui::queue_entry_ids(view.chosen_rows()),
        std::vector<wiola::engine::QueueEntryId>{id_at(playlist, 0)});
}

TEST(TrackTableView, RetainsTagWidthAndOrderWhenHiddenAndReappearing)
{
    wiola::gui::TrackTableView view;
    wiola::app::TagKeyCatalog catalog;
    view.set_tag_catalog(&catalog);

    wiola::library::InMemoryRepository repository;
    wiola::library::TrackRecord record;
    record.id = {"one"};
    record.tags = {
        {.id = {"tag"}, .key = "Genre", .value = "Jazz"}
    };
    repository.put_track(record);
    catalog.upsert(record);
    view.show_library(repository);

    auto* genre = action(*view.horizontalHeader(), "Tag: Genre");

    ASSERT_NE(genre, nullptr);

    genre->setChecked(true);
    view.setColumnWidth(5, 237);
    view.horizontalHeader()->moveSection(5, 1);
    genre->setChecked(false);
    catalog.remove(record.id);
    view.show_library(repository);
    catalog.upsert(record);
    view.show_library(repository);
    genre = action(*view.horizontalHeader(), "Tag: Genre");
    ASSERT_NE(genre, nullptr);

    genre->setChecked(true);
    EXPECT_EQ(view.columnWidth(5), 237);
    EXPECT_EQ(view.horizontalHeader()->visualIndex(5), 1);
    EXPECT_EQ(wiola::gui::tag_track_column(" Genre ").id, wiola::gui::tag_track_column("genre").id);
}

TEST(TrackTableView, MetadataRefreshKeepsSelectionAndFilteringClearsHiddenSelections)
{
    wiola::gui::TrackTableView view;
    wiola::gui::TrackRow first, second;
    first.id = wiola::library::PlaylistEntryId{"one"};
    first.metadata.title = "Alpha";
    second.id = wiola::library::PlaylistEntryId{"two"};
    second.metadata.title = "Beta";
    view.show_rows({first, second});
    view.selectRow(0);

    int changes = 0;
    QObject::connect(view.selectionModel(), &QItemSelectionModel::selectionChanged,
        [&] { ++changes; });

    first.metadata.artist = "Changed";
    view.show_rows({first, second});
    EXPECT_EQ(changes, 0);
    EXPECT_EQ(view.chosen_rows(), std::vector<wiola::gui::TrackRowId>{first.id});

    wiola::library::SearchQuery query;
    query.title = "beta";
    wiola::testing::set_track_query(view, query);
    EXPECT_TRUE(view.chosen_rows().empty());
    EXPECT_FALSE(view.currentIndex().isValid());

    wiola::testing::set_track_query(view, {});
    EXPECT_TRUE(view.chosen_rows().empty());
}

TEST(TrackTableView, HeaderClicksSortOnlyTheViewAndApplyIsExplicit)
{
    wiola::gui::TrackTableView view;
    wiola::engine::Playlist playlist;
    playlist.set({wiola::media::local_resource("b.wav"), wiola::media::local_resource("a.wav")});
    playlist.describe(id_at(playlist, 0),
        {.title = "Zulu", .artist = {}, .album = {}, .duration = {}});
    playlist.describe(id_at(playlist, 1),
        {.title = "Alpha", .artist = {}, .album = {}, .duration = {}});

    wiola::library::InMemoryRepository repository;
    view.show_library(repository);
    view.show_rows(wiola::gui::queue_rows(playlist.tracks()));

    emit view.horizontalHeader()->sectionClicked(1);

    EXPECT_EQ(wiola::gui::queue_entry_ids(view.displayed_rows()),
        (std::vector<wiola::engine::QueueEntryId>{id_at(playlist, 1), id_at(playlist, 0)}));
    EXPECT_EQ(playlist.tracks()[0].resource(), wiola::media::local_resource("b.wav"));

    emit view.horizontalHeader()->sectionClicked(1);

    EXPECT_EQ(wiola::gui::queue_entry_ids(view.displayed_rows()),
        (std::vector<wiola::engine::QueueEntryId>{id_at(playlist, 0), id_at(playlist, 1)}));

    QAction* apply = action(view, "Apply displayed order to playback");

    ASSERT_NE(apply, nullptr);

    int requests = 0;
    QObject::connect(&view, &wiola::gui::TrackTableView::order_application_asked,
        [&requests] { ++requests; });

    apply->trigger();
    EXPECT_EQ(requests, 1);
    EXPECT_EQ(playlist.tracks()[0].resource(), wiola::media::local_resource("b.wav"));
}

TEST(TrackTableView, HeaderModifiersExtendAndToggleSortKeysWithoutChangingTheQueue)
{
    wiola::gui::TrackTableView view;
    wiola::engine::Playlist playlist;
    playlist.set({wiola::media::local_resource("same.wav"),
        wiola::media::local_resource("same.wav"), wiola::media::local_resource("other.wav")});
    playlist.describe(id_at(playlist, 0),
        {.title = "Same", .artist = "Zulu", .album = {}, .duration = {}});
    playlist.describe(id_at(playlist, 1),
        {.title = "Same", .artist = "Alpha", .album = {}, .duration = {}});
    playlist.describe(id_at(playlist, 2),
        {.title = "Last", .artist = "Beta", .album = {}, .duration = {}});

    wiola::library::InMemoryRepository repository;
    wiola::library::TrackRecord record;
    record.id = wiola::app::media_id_for("same.wav");
    record.tags = {
        {.id = wiola::library::TagId{"tag-1"}, .key = "Genre", .value = "Jazz"}
    };
    ASSERT_TRUE(repository.put_track(record));

    wiola::app::TagKeyCatalog catalog;
    catalog.upsert(record);
    view.set_tag_catalog(&catalog);
    view.show_library(repository);

    auto* genre = action(*view.horizontalHeader(), "Tag: Genre");

    ASSERT_NE(genre, nullptr);

    genre->setChecked(true);
    view.show_rows(wiola::gui::queue_rows(playlist.tracks()));
    view.selectRow(1);
    view.resize(1000, 400);
    view.show();
    QApplication::processEvents();

    const auto click = [&view](int column, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
        auto* header = view.horizontalHeader();
        const QPoint point{header->sectionViewportPosition(column) +
                header->sectionSize(column) / 2,
            header->height() / 2};
        QTest::mouseClick(header->viewport(), Qt::LeftButton, modifiers, point);
    };
    click(1);
    click(2, Qt::ShiftModifier);
    EXPECT_EQ(wiola::gui::queue_entry_ids(view.displayed_rows()),
        (std::vector{id_at(playlist, 2), id_at(playlist, 1), id_at(playlist, 0)}));

    click(2, Qt::ControlModifier);
    EXPECT_EQ(wiola::gui::queue_entry_ids(view.displayed_rows()),
        (std::vector{id_at(playlist, 2), id_at(playlist, 0), id_at(playlist, 1)}));

    click(5, Qt::ShiftModifier);
    EXPECT_EQ(wiola::gui::queue_entry_ids(view.displayed_rows()),
        (std::vector{id_at(playlist, 2), id_at(playlist, 0), id_at(playlist, 1)}));
    EXPECT_EQ(wiola::gui::queue_entry_ids(view.chosen_rows()), std::vector{id_at(playlist, 1)});
    EXPECT_EQ(playlist.tracks()[0].id(), id_at(playlist, 0));
    EXPECT_EQ(playlist.tracks()[1].resource(), wiola::media::local_resource("same.wav"));
}

std::vector<wiola::gui::TrackRow> reorder_rows()
{
    std::vector<wiola::gui::TrackRow> rows;

    for (const auto* name : {"a", "b", "c", "d"}) {
        wiola::gui::TrackRow row;
        row.id = wiola::library::PlaylistEntryId{name};
        row.metadata.title = name;
        rows.push_back(std::move(row));
    }

    return rows;
}

TEST(TrackTableView, DragMovesSubmitTypedOccurrenceIntentsWithoutMutatingRows)
{
    using namespace wiola;

    gui::TrackTableView view;
    view.set_capabilities(gui::TrackCapabilities::playlist());
    view.show_rows(reorder_rows());
    view.resize(600, 400);
    view.show();
    QApplication::processEvents();

    std::vector<app::PlaylistReorder> requests;
    QObject::connect(&view, &gui::TrackTableView::reorder_requested,
        [&](auto request) { requests.push_back(std::move(request)); });
    ASSERT_TRUE(wiola::testing::drop_playlist_entries(view, {{"b"}, {"c"}}, 0));
    ASSERT_EQ(requests.size(), 1);
    EXPECT_EQ(requests[0].displayed,
        (std::vector<library::PlaylistEntryId>{{"a"}, {"b"}, {"c"}, {"d"}}));
    EXPECT_EQ(requests[0].moved, (std::vector<library::PlaylistEntryId>{{"b"}, {"c"}}));
    EXPECT_EQ(requests[0].before, library::PlaylistEntryId{"a"});
    EXPECT_EQ(view.displayed_rows().front(), gui::TrackRowId{library::PlaylistEntryId{"a"}});

    ASSERT_TRUE(wiola::testing::drop_playlist_entries(view, {{"a"}}, 4));
    ASSERT_EQ(requests.size(), 2);
    EXPECT_FALSE(requests.back().before);
    ASSERT_TRUE(wiola::testing::drop_playlist_entries(view, {{"b"}}, 1));
    EXPECT_EQ(requests.size(), 2);
    EXPECT_FALSE(view.findChild<QFrame*>("playlistDropIndicator")->isVisible());
}

TEST(TrackTableView, RejectsForeignEmptyAndStaleDragsAndNonPlaylistContexts)
{
    using namespace wiola;

    gui::TrackTableView view, other;
    view.set_capabilities(gui::TrackCapabilities::playlist());
    view.show_rows(reorder_rows());
    view.show();
    QApplication::processEvents();
    gui::TrackReorderData foreign{other, {{"a"}}};
    QDragEnterEvent enter{
        {2, 2},
        Qt::MoveAction, &foreign, Qt::LeftButton, Qt::NoModifier
    };
    QApplication::sendEvent(view.viewport(), &enter);
    EXPECT_FALSE(enter.isAccepted());

    QMimeData external;
    external.setText("a file path is not an occurrence identity");
    QDragEnterEvent plain{
        {2, 2},
        Qt::MoveAction, &external, Qt::LeftButton, Qt::NoModifier
    };
    QApplication::sendEvent(view.viewport(), &plain);
    EXPECT_FALSE(plain.isAccepted());
    EXPECT_FALSE(wiola::testing::drop_playlist_entries(view, {}, 0));
    EXPECT_FALSE(wiola::testing::drop_playlist_entries(view, {{"missing"}}, 0));

    for (const auto capabilities :
        {gui::TrackCapabilities::queue(), gui::TrackCapabilities::workspace()}) {
        view.set_capabilities(capabilities);
        EXPECT_FALSE(view.dragEnabled());
        EXPECT_FALSE(view.acceptDrops());
        EXPECT_FALSE(wiola::testing::drop_playlist_entries(view, {{"a"}}, 0));
    }
}

TEST(TrackTableView, AltArrowsMoveSelectedBlocksAndRespectTheListBounds)
{
    using namespace wiola;

    gui::TrackTableView view;
    view.set_capabilities(gui::TrackCapabilities::playlist());
    view.show_rows(reorder_rows());
    view.selectionModel()->select(QItemSelection{view.model()->index(1, 0),
                                      view.model()->index(2, 0)},
        QItemSelectionModel::Select | QItemSelectionModel::Rows);
    std::vector<app::PlaylistReorder> requests;
    QObject::connect(&view, &gui::TrackTableView::reorder_requested,
        [&](auto request) { requests.push_back(std::move(request)); });
    QTest::keyClick(&view, Qt::Key_Up, Qt::AltModifier);
    ASSERT_EQ(requests.size(), 1);
    EXPECT_EQ(requests.back().before, library::PlaylistEntryId{"a"});
    EXPECT_EQ(requests.back().moved, (std::vector<library::PlaylistEntryId>{{"b"}, {"c"}}));

    QTest::keyClick(&view, Qt::Key_Down, Qt::AltModifier);
    ASSERT_EQ(requests.size(), 2);
    EXPECT_FALSE(requests.back().before);

    view.selectRow(0);
    QTest::keyClick(&view, Qt::Key_Up, Qt::AltModifier);
    view.selectRow(3);
    QTest::keyClick(&view, Qt::Key_Down, Qt::AltModifier);
    view.clearSelection();
    QTest::keyClick(&view, Qt::Key_Up, Qt::AltModifier);
    EXPECT_EQ(requests.size(), 2);
}

TEST(TrackTableView, NativeMouseGestureStartsAnOccurrenceDragWithoutDeletingRows)
{
    using namespace wiola;

    gui::TrackTableView view;
    view.set_capabilities(gui::TrackCapabilities::playlist());
    view.show_rows(reorder_rows());
    view.resize(600, 400);
    view.show();
    QApplication::processEvents();
    const auto point = view.visualRect(view.model()->index(1, 0)).center();
    bool observed = false;
    QTest::mousePress(view.viewport(), Qt::LeftButton, Qt::NoModifier, point);
    ASSERT_TRUE(view.dragEnabled());
    ASSERT_TRUE(view.model()->flags(view.model()->index(1, 0)).testFlag(Qt::ItemIsDragEnabled));
    ASSERT_FALSE(view.selectionModel()->selectedRows().empty());
    QTimer::singleShot(0, &view, [&] {
        if (auto* drag = view.findChild<QDrag*>()) {
            const auto* data = dynamic_cast<const gui::TrackReorderData*>(drag->mimeData());
            observed = data && data->source() == &view && !data->moved().empty();
        }
        QDrag::cancel();
    });
    const auto send_move = [&](QPoint position) {
        QMouseEvent move{QEvent::MouseMove, QPointF{position},
            QPointF{view.viewport()->mapToGlobal(position)}, Qt::NoButton, Qt::LeftButton,
            Qt::NoModifier};
        QApplication::sendEvent(view.viewport(), &move);
    };
    send_move(point + QPoint{1, 0});
    const QPoint moved = point + QPoint{QApplication::startDragDistance() + 5, 0};
    send_move(moved);
    auto* pending_drag = view.findChild<QDrag*>();
    if (pending_drag) {
        const auto* data = dynamic_cast<const gui::TrackReorderData*>(pending_drag->mimeData());
        observed = observed || (data && data->source() == &view && !data->moved().empty());
    }
    QTest::mouseRelease(view.viewport(), Qt::LeftButton, Qt::NoModifier, moved);

    EXPECT_TRUE(observed);
    EXPECT_EQ(view.model()->rowCount(), 4);
}

TEST(TrackTableView, UnresolvedRestorationIsBoundedAndDoesNotResurrectRemovedSelection)
{
    using namespace wiola::gui;
    TrackTableView view;
    BrowserViewState saved;
    const TrackRowId missing = wiola::library::PlaylistEntryId{"removed"};
    saved.selected.assign(10001, missing);
    saved.current = missing;
    saved.anchor = missing;
    saved.columns[CustomTagColumn{"Mood"}] = {.width = 180, .order = 5, .visible = true};

    view.restore_browser_state(saved);
    const auto pending = view.capture_browser_state();
    EXPECT_EQ(pending.selected.size(), 10000);
    EXPECT_EQ(pending.current, missing);
    EXPECT_EQ(view.model()->columnCount(), StandardTrackColumn::num_columns + 1);

    int changes{};
    QObject::connect(&view, &TrackTableView::browser_preferences_changed, [&] { ++changes; });
    view.finish_browser_restore();
    EXPECT_EQ(changes, 1);

    TrackRow returned;
    returned.id = missing;
    view.show_rows({returned});
    EXPECT_TRUE(view.chosen_rows().empty());
    EXPECT_FALSE(view.capture_browser_state().current);
}

TEST(TrackTableView, ReorderingRejectsMixedOccurrencesAndInvalidDropActions)
{
    using namespace wiola::gui;
    QTableView table;
    TrackTableModel model{table};
    table.setModel(&model);
    table.setSelectionBehavior(QAbstractItemView::SelectRows);

    auto rows = reorder_rows();
    rows.back().id = wiola::engine::QueueEntryId{42};
    model.show_rows(rows);
    int requests{};
    TrackReordering reordering{table, model, [&](auto) { ++requests; }};

    reordering.start();
    reordering.set_available(true);
    reordering.start();
    table.selectRow(static_cast<int>(rows.size() - 1));
    reordering.start();

    QKeyEvent key{QEvent::KeyPress, Qt::Key_Up, Qt::AltModifier};
    EXPECT_TRUE(reordering.key(key));
    EXPECT_EQ(requests, 0);

    TrackReorderData data{table, {std::get<wiola::library::PlaylistEntryId>(rows.front().id)}};
    QDragEnterEvent copy{{}, Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier};
    EXPECT_FALSE(reordering.enter(copy));

    QDropEvent mixed{{}, Qt::MoveAction, &data, Qt::LeftButton, Qt::NoModifier};
    reordering.drop(mixed);
    EXPECT_FALSE(mixed.isAccepted());
    EXPECT_EQ(requests, 0);

    QMimeData foreign;
    QDragMoveEvent move{{}, Qt::MoveAction, &foreign, Qt::LeftButton, Qt::NoModifier};
    reordering.move(move);
    EXPECT_FALSE(move.isAccepted());

    QDropEvent invalid{{}, Qt::MoveAction, &foreign, Qt::LeftButton, Qt::NoModifier};
    reordering.drop(invalid);
    EXPECT_FALSE(invalid.isAccepted());
    EXPECT_TRUE(table.findChild<QFrame*>("playlistDropIndicator")->isHidden());
    EXPECT_EQ(requests, 0);
}

TEST(TrackTableView, PerPixelAnchorRestorationPreservesTheVisibleTrackOffset)
{
    using namespace wiola::gui;
    auto rows = reorder_rows();
    rows.resize(100, rows.front());
    for (std::size_t i = 0; i < rows.size(); ++i)
        rows[i].id = wiola::library::PlaylistEntryId{std::to_string(i)};
    TrackTableView view;
    view.setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    view.resize(view.sizeHint().width(),
        view.horizontalHeader()->height() + view.verticalHeader()->defaultSectionSize() * 2);
    view.show_rows(rows);
    view.show();
    QApplication::processEvents();
    const auto index = view.model()->index(1, 0);
    view.scrollTo(index, QAbstractItemView::PositionAtTop);
    view.verticalScrollBar()->setValue(view.verticalScrollBar()->value() + view.rowHeight(1) / 2);
    const auto saved = view.capture_browser_state();
    ASSERT_TRUE(saved.anchor);
    ASSERT_GT(view.verticalScrollBar()->value(), 0);
    ASSERT_LT(saved.anchor_offset, 0);

    view.verticalScrollBar()->setValue(0);
    view.restore_browser_state(saved);
    view.finish_browser_restore();
    const auto restored = view.capture_browser_state();
    EXPECT_EQ(restored.anchor, saved.anchor);
    EXPECT_EQ(restored.anchor_offset, saved.anchor_offset);
}

TEST(TrackTableView, FilteringAwayTheKeyboardCurrentTrackClearsItsCurrentIndex)
{
    using namespace wiola::gui;
    TrackTableView view;
    const auto rows = reorder_rows();
    view.show_rows(rows);
    view.setCurrentIndex(view.model()->index(0, 0));
    ASSERT_TRUE(view.currentIndex().isValid());

    TrackViewState filtered;
    filtered.query.title = "not present";
    view.set_view_state(filtered);
    EXPECT_FALSE(view.currentIndex().isValid());
    EXPECT_TRUE(view.chosen_rows().empty());
    EXPECT_EQ(view.visible_count(), 0);
}

TEST(TrackTableView, LeavingAnAcceptedDragClearsItsInsertionFeedbackWithoutSubmitting)
{
    using namespace wiola::gui;
    TrackTableView view;
    view.set_capabilities(TrackCapabilities::playlist());
    auto rows = reorder_rows();
    view.show_rows(rows);
    view.show();
    QApplication::processEvents();
    TrackReorderData data{view, {std::get<wiola::library::PlaylistEntryId>(rows.front().id)}};
    const auto point = view.visualRect(view.model()->index(1, 0)).center();
    QDragEnterEvent enter{point, Qt::MoveAction, &data, Qt::LeftButton, Qt::NoModifier};
    QApplication::sendEvent(view.viewport(), &enter);
    ASSERT_TRUE(enter.isAccepted());
    QDragMoveEvent move{point, Qt::MoveAction, &data, Qt::LeftButton, Qt::NoModifier};
    QApplication::sendEvent(view.viewport(), &move);
    auto* indicator = view.findChild<QFrame*>("playlistDropIndicator");
    ASSERT_NE(indicator, nullptr);
    ASSERT_FALSE(indicator->isHidden());

    int submitted{};
    QObject::connect(&view, &TrackTableView::reorder_requested, [&](auto) { ++submitted; });
    QDragLeaveEvent leave;
    QApplication::sendEvent(view.viewport(), &leave);
    EXPECT_TRUE(indicator->isHidden());
    EXPECT_EQ(submitted, 0);
    EXPECT_EQ(view.displayed_rows().size(), rows.size());
}

TEST(TrackTableView, MissingCatalogTagsRemainAvailableWhileTheirSavedColumnsAreVisible)
{
    using namespace wiola::gui;
    TrackTableView view;
    BrowserViewState saved;
    saved.columns[CustomTagColumn{"Mood"}] = {.width = 180, .order = 5, .visible = true};
    view.restore_browser_state(saved);
    view.finish_browser_restore();
    wiola::library::InMemoryRepository empty_catalog;
    view.show_library(empty_catalog);
    EXPECT_EQ(view.model()->columnCount(), StandardTrackColumn::num_columns + 1);
    auto* header = view.horizontalHeader();
    const auto actions = header->actions();
    EXPECT_TRUE(std::ranges::any_of(actions, [](const auto* action) {
        return action->property("tagKey").toString() == "Mood" && action->isChecked();
    }));
    const auto accepted = view.view_state();
    header->sectionClicked(-1);
    header->sectionClicked(0);
    EXPECT_EQ(view.view_state(), accepted);
}

} // namespace

int main(int argc, char** argv)
{
#ifdef WIOLA_TEST_TSAN
    // Avoid native font discovery threads in the uninstrumented system Qt build.
    qputenv("QT_QPA_PLATFORM", "minimal");
#else
    qputenv("QT_QPA_PLATFORM", "offscreen");
#endif
    testing::InitGoogleTest(&argc, argv);

    QApplication application{argc, argv};

    return RUN_ALL_TESTS();
}
