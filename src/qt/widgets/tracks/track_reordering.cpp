/**
 * @file
 * @brief Playlist drag feedback, native move gestures, and keyboard ordering.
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

#include "track_reordering.hpp"
#include "track_table_model.hpp"

#include <QDrag>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFrame>
#include <QKeyEvent>
#include <QStyle>

#include <algorithm>
#include <utility>

namespace wiola::gui {

TrackReorderData::TrackReorderData(QTableView& source, std::vector<library::PlaylistEntryId> moved)
    : source_{&source}
    , moved_{std::move(moved)}
{
    setData("application/x-wiola-playlist-entries", "1");
}

TrackReordering::TrackReordering(QTableView& table, TrackTableModel& model, Submit submit)
    : QObject{&table}
    , table_{&table}
    , model_{&model}
    , indicator_{new QFrame{table.viewport()}}
    , submit_{std::move(submit)}
{
    indicator_->setObjectName("playlistDropIndicator");
    indicator_->setAttribute(Qt::WA_TransparentForMouseEvents);
    indicator_->setBackgroundRole(QPalette::Highlight);
    indicator_->setAutoFillBackground(true);
    indicator_->hide();
}

void TrackReordering::set_available(bool available)
{
    available_ = available;
    table_->setDragDropMode(available ? QAbstractItemView::InternalMove
                                      : QAbstractItemView::NoDragDrop);
    table_->setDefaultDropAction(Qt::MoveAction);
    table_->setDropIndicatorShown(false);

    if (!available)
        leave();
}

void TrackReordering::start()
{
    if (!available_ || !table_ || !model_ || model_->projection_pending())
        return;

    std::vector<library::PlaylistEntryId> moved;

    for (const auto& index : table_->selectionModel()->selectedRows()) {
        const auto id = model_->row_id(index);

        if (!id || !std::holds_alternative<library::PlaylistEntryId>(*id))
            return;

        moved.push_back(std::get<library::PlaylistEntryId>(*id));
    }

    if (moved.empty())
        return;

    QPointer<TrackReordering> alive{this};
    QPointer<QDrag> drag{new QDrag{table_}};
    drag->setMimeData(new TrackReorderData{*table_, std::move(moved)});
    drag->exec(Qt::MoveAction);

    if (drag)
        drag->deleteLater();

    if (alive)
        leave();
}

const TrackReorderData* TrackReordering::accepted_data(const QDropEvent& event) const
{
    if (!available_ || !table_ || !model_ || model_->projection_pending() ||
        !(event.possibleActions() & Qt::MoveAction))
        return nullptr;

    const auto* data = dynamic_cast<const TrackReorderData*>(event.mimeData());

    if (!data || data->source() != table_ || data->moved().empty())
        return nullptr;

    for (const auto& id : data->moved())
        if (!model_->index_of(TrackRowId{id}).isValid())
            return nullptr;

    return data;
}

int TrackReordering::insertion_row(const QPoint& position) const
{
    const int row = table_->rowAt(position.y());

    if (row < 0)
        return position.y() < 0 ? 0 : model_->rowCount();

    const int middle = table_->rowViewportPosition(row) + table_->rowHeight(row) / 2;
    return position.y() < middle ? row : row + 1;
}

std::optional<app::PlaylistReorder>
TrackReordering::request(std::vector<library::PlaylistEntryId> moved, int before) const
{
    app::PlaylistReorder result;
    result.moved = std::move(moved);

    for (int row = 0; row < model_->rowCount(); ++row) {
        const auto id = model_->row_id(model_->index(row, 0));

        if (!id || !std::holds_alternative<library::PlaylistEntryId>(*id))
            return {};

        result.displayed.push_back(std::get<library::PlaylistEntryId>(*id));
    }

    if (before < static_cast<int>(result.displayed.size()))
        result.before = result.displayed[static_cast<std::size_t>(before)];

    return result;
}

bool TrackReordering::enter(QDragEnterEvent& event)
{
    if (!accepted_data(event)) {
        event.ignore();
        return false;
    }

    event.setDropAction(Qt::MoveAction);
    event.accept();
    return true;
}

void TrackReordering::move(QDragMoveEvent& event)
{
    if (!accepted_data(event)) {
        leave();
        event.ignore();
        return;
    }

    const int row = insertion_row(event.position().toPoint());
    const int count = model_->rowCount();
    int y = 0;

    if (row < count)
        y = table_->rowViewportPosition(row);
    else if (count > 0)
        y = table_->rowViewportPosition(count - 1) + table_->rowHeight(count - 1);
    const int height = std::max(1, table_->style()->pixelMetric(QStyle::PM_DefaultFrameWidth));
    indicator_->setGeometry(0, std::max(0, y - height / 2), table_->viewport()->width(), height);
    indicator_->show();
    indicator_->raise();
    event.setDropAction(Qt::MoveAction);
    event.accept();
}

void TrackReordering::leave()
{
    if (indicator_)
        indicator_->hide();
}

void TrackReordering::drop(QDropEvent& event)
{
    leave();
    const auto* data = accepted_data(event);

    if (!data) {
        event.ignore();
        return;
    }

    auto edit = request(data->moved(), insertion_row(event.position().toPoint()));

    if (!edit) {
        event.ignore();
        return;
    }

    event.setDropAction(Qt::MoveAction);
    event.accept();

    if (edit->before && std::ranges::find(edit->moved, *edit->before) != edit->moved.end())
        return;

    const auto submit = submit_;

    if (submit)
        submit(std::move(*edit));
}

bool TrackReordering::key(QKeyEvent& event)
{
    if (!available_ || event.modifiers() != Qt::AltModifier ||
        (event.key() != Qt::Key_Up && event.key() != Qt::Key_Down))
        return false;

    if (!table_ || !model_ || model_->projection_pending())
        return true;

    std::vector<library::PlaylistEntryId> moved;
    int first = model_->rowCount(), last = -1;

    for (const auto& index : table_->selectionModel()->selectedRows()) {
        const auto id = model_->row_id(index);

        if (!id || !std::holds_alternative<library::PlaylistEntryId>(*id))
            return true;

        moved.push_back(std::get<library::PlaylistEntryId>(*id));
        first = std::min(first, index.row());
        last = std::max(last, index.row());
    }

    if (last < 0 || (event.key() == Qt::Key_Up ? first == 0 : last + 1 == model_->rowCount()))
        return true;

    auto edit = request(std::move(moved), event.key() == Qt::Key_Up ? first - 1 : last + 2);
    const auto submit = submit_;

    if (edit && submit)
        submit(std::move(*edit));

    return true;
}

} // namespace wiola::gui
