/**
 * @file
 * @brief Scoped playlist drag data and manual ordering gestures.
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

#include <wiola/app/library/playlist_order.hpp>

#include <QMimeData>
#include <QObject>
#include <QPointer>
#include <QTableView>

#include <functional>

class QDragEnterEvent;
class QDragMoveEvent;
class QDropEvent;
class QFrame;
class QKeyEvent;

namespace wiola::gui {

class TrackTableModel;

/// In-process drag data. Identity and source are retained without serializing file paths.
class TrackReorderData final : public QMimeData {
public:
    TrackReorderData(QTableView& source, std::vector<library::PlaylistEntryId> moved);

    [[nodiscard]] QTableView* source() const { return source_.data(); }

    [[nodiscard]] const auto& moved() const { return moved_; }

private:
    QPointer<QTableView> source_;
    std::vector<library::PlaylistEntryId> moved_;
};

/// Owns drag feedback and keyboard gestures; submits values without modifying a playlist.
class TrackReordering final : public QObject {
public:
    using Submit = std::function<void(app::PlaylistReorder)>;
    TrackReordering(QTableView& table, TrackTableModel& model, Submit submit);

    void set_available(bool available);
    void start();
    bool enter(QDragEnterEvent& event);
    void move(QDragMoveEvent& event);
    void leave();
    void drop(QDropEvent& event);
    bool key(QKeyEvent& event);

private:
    [[nodiscard]] const TrackReorderData* accepted_data(const QDropEvent& event) const;
    [[nodiscard]] int insertion_row(const QPoint& position) const;
    [[nodiscard]] std::optional<app::PlaylistReorder>
    request(std::vector<library::PlaylistEntryId> moved, int before) const;

    QPointer<QTableView> table_;
    QPointer<TrackTableModel> model_;
    QPointer<QFrame> indicator_;
    Submit submit_;
    bool available_{};
};

} // namespace wiola::gui
