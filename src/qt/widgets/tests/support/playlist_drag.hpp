#pragma once

#include <qt/widgets/tracks/track_reordering.hpp>
#include <qt/widgets/tracks/track_table_view.hpp>

#include <QApplication>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>

namespace wiola::testing {

inline bool drop_playlist_entries(wiola::gui::TrackTableView& view,
    std::vector<wiola::library::PlaylistEntryId> entries, int before)
{
    wiola::gui::TrackReorderData data{view, std::move(entries)};
    const QPoint point = before < view.model()->rowCount()
        ? view.visualRect(view.model()->index(before, 0)).topLeft() + QPoint{2, 2}
        : QPoint{2, view.viewport()->height() - 2};
    QDragEnterEvent enter{point, Qt::MoveAction, &data, Qt::LeftButton, Qt::NoModifier};
    QApplication::sendEvent(view.viewport(), &enter);

    if (!enter.isAccepted())
        return false;

    QDragMoveEvent move{point, Qt::MoveAction, &data, Qt::LeftButton, Qt::NoModifier};
    QApplication::sendEvent(view.viewport(), &move);
    QDropEvent drop{QPointF{point}, Qt::MoveAction, &data, Qt::LeftButton, Qt::NoModifier};
    QApplication::sendEvent(view.viewport(), &drop);

    return move.isAccepted() && drop.isAccepted();
}

} // namespace wiola::testing
