/**
 * @file
 * @brief Reusable track table with stable selection and user-visible column controls.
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

#ifndef Q_MOC_RUN
#include "track_table_model.hpp"

#include <app/library/tag_key_catalog.hpp>
#include <wiola/app/library/playlist_order.hpp>
#include <wiola/presentation/tracks/browser_view_state.hpp>
#include <wiola/presentation/tracks/track_commands.hpp>
#endif

#include <QKeyEvent>
#include <QTableView>

#include <map>
#include <optional>
#include <vector>

class QAction;
class QMenu;

namespace wiola::gui {

class TrackReordering;

class TrackTableView final : public QTableView {
    Q_OBJECT

public:
    explicit TrackTableView(QWidget* parent = nullptr);

    void set_search_index(const app::SearchIndex* index) { model_.set_search_index(index); }

    void set_artwork_source(std::function<media::ArtworkReference(const library::MediaId&)> source,
        std::function<void(const library::MediaId&)> request)
    {
        model_.set_artwork_source(std::move(source), std::move(request));
    }

    void refresh_artwork(const library::MediaId& media) { model_.refresh_artwork(media); }

    void set_tag_catalog(const app::TagKeyCatalog* catalog)
    {
        tag_catalog_ = catalog;
        catalog_revision_.reset();
    }

    [[nodiscard]] gui::BrowserViewState capture_browser_state();
    void restore_browser_state(gui::BrowserViewState state);
    void finish_browser_restore();

    void defer_browser_restore() { finish_restore_requested_ = false; }

    void set_capabilities(TrackCapabilities capabilities);
    void show_rows(const std::vector<TrackRow>& tracks, std::optional<TrackRowId> current = {},
        const library::LibraryRepository* repository = nullptr);
    void show_library(const library::LibraryRepository& repository);
    void bind_library(const library::LibraryRepository& repository);
    void refresh_catalog();
    void update_rows(const std::vector<TrackRow>& rows,
        const library::LibraryRepository* repository = nullptr);

    void set_playing_row(std::optional<TrackRowId> current)
    {
        model_.set_current(std::move(current));
    }

    void set_playback(std::optional<TrackPlayback> playback)
    {
        model_.set_playback(std::move(playback));
    }

    void set_custom_tags_visible(bool visible);
    bool set_view_state(TrackViewState state);

    [[nodiscard]] const TrackViewState& view_state() const noexcept { return model_.view_state(); }

    [[nodiscard]] std::size_t visible_count() const;
    [[nodiscard]] std::size_t total_count() const;

    [[nodiscard]] bool projection_pending() const { return model_.projection_pending(); }

    [[nodiscard]] std::vector<TrackRowId> displayed_rows() const;
    [[nodiscard]] std::vector<TrackRowId> chosen_rows() const;

signals:
    void reorder_requested(wiola::app::PlaylistReorder request);
    void presentation_restored();
    void browser_preferences_changed();
    void row_chosen(wiola::gui::TrackRowId id);
    void view_state_changed();
    void removal_asked();
    void append_asked();
    void edit_asked();
    void transfer_active_asked();
    void playlist_menu_requested(QMenu* menu, wiola::gui::TrackCommand command);
    void transfer_destination_asked();
    void transfer_move_asked();
    void order_application_asked();

protected:
    void startDrag(Qt::DropActions actions) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    void refresh_command_text();

    void apply_pending_restore();
    void apply_projection(const std::function<void()>& apply);
    void remember_columns();
    void restore_columns();
    void rebuild_tag_actions();
    void update_tag_columns();
    void sort_column(int column, bool extend);
    void update_sort_indicator();
    void restore_selection(const std::vector<TrackRowId>& selected,
        const std::optional<TrackRowId>& current);

    std::optional<gui::BrowserViewState> pending_restore_;
    bool projecting_{false};
    bool finish_restore_requested_{};
    TrackCapabilities capabilities_{TrackCapabilities::all()};
    const char* remove_source_{QT_TRANSLATE_NOOP("wiola::gui::Text", "Remove selected tracks")};
    const char* tooltip_source_{
        QT_TRANSLATE_NOOP("wiola::gui::Text", "Double-click a track or press Enter to play it")};
    std::map<TrackCommand, QAction*> command_actions_;
    std::map<TrackColumnId, QAction*> column_actions_;
    TrackTableModel model_;
    TrackReordering* reordering_{nullptr};
    const library::LibraryRepository* catalog_repository_{};
    std::optional<std::uint64_t> catalog_revision_;
    const app::TagKeyCatalog* tag_catalog_{nullptr};
    std::map<TrackColumnId, TrackColumnLayout> column_layout_;
    std::vector<TrackColumnId> column_order_;
    std::vector<std::string> available_tags_;
    std::vector<std::string> visible_tags_;
    std::vector<QAction*> tag_actions_;
};

} // namespace wiola::gui
