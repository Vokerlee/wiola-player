/**
 * @file
 * @brief A length of time, written the way a listener reads it.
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

#include "document_command_router.hpp"

#include <qt/localization/text.hpp>
#include <qt/widgets/documents/playlist_name.hpp>
#include <wiola/app/library/playlist_transfer.hpp>
#include <wiola/library/records.hpp>
#include <wiola/media/local/resource.hpp>
#include <wiola/qt/paths.hpp>

#include <algorithm>

namespace wiola::gui {

DocumentCommandOutcome queue_command_outcome(const app::ControlResult& result, QString accepted,
    QString rejected, std::optional<engine::OpenResult> opened)
{
    const auto* effect = std::get_if<app::ControlEffect>(&result);
    if (!effect)
        return {std::move(rejected)};
    return {effect->durability == app::ControlDurability::failed
            ? Text::tr("The play queue could not be saved.")
            : std::move(accepted),
        effect->changed, opened};
}

DocumentCommandRouter::DocumentCommandRouter(app::LibrarySession& library,
    app::PlaybackService& playback, app::PlayerControl& control, PlayerDialogs& dialogs,
    Observer observer, QObject* parent)
    : QObject{parent}
    , library_{&library}
    , playback_{playback}
    , control_{control}
    , dialogs_{dialogs}
    , observer_{std::move(observer)}
{
}

void DocumentCommandRouter::publish(DocumentCommandOutcome outcome)
{
    const auto observer = observer_;
    if (observer)
        observer(outcome);
}

void DocumentCommandRouter::open(std::vector<std::filesystem::path> paths, bool append)
{
    if (!library_ || paths.empty())
        return;

    const auto first = platform::qt::QtPathAdapter::to_qt(paths.front().filename());

    for (const auto& path : paths)
        library_->request_metadata(path);

    const auto result = append ? control_.append_resources(media::local_resources(paths))
                               : control_.open_resources(media::local_resources(paths));
    const auto* effect = std::get_if<app::ControlEffect>(&result);
    const auto message = append ? Text::tr("%n track(s) added to play queue", nullptr,
                                      static_cast<int>(effect ? effect->accepted_count : 0))
                                : Text::tr("Opening %1…").arg(first);
    publish(queue_command_outcome(result, message, Text::tr("Could not open the selected tracks"),
        append ? std::nullopt : std::optional{playback_.open_result()}));
}

void DocumentCommandRouter::choose_tracks(bool append)
{
    if (!library_)
        return;

    const QPointer<DocumentCommandRouter> alive{this};
    const auto paths = dialogs_.tracks(playback_.playback_extensions());

    if (alive && library_)
        open(paths, append);
}

void DocumentCommandRouter::choose_add_tracks(DocumentId document)
{
    if (!library_ || (!document.is_queue() && !document.playlist()))
        return;

    const auto* playlist = document.playlist();

    if (playlist && !library_->repository().playlist(*playlist))
        return;

    const QPointer<DocumentCommandRouter> alive{this};
    auto paths = dialogs_.tracks(playback_.playback_extensions());

    if (!alive || !library_ || paths.empty())
        return;

    if (document.is_queue()) {
        open(std::move(paths), true);
        return;
    }

    std::vector<app::MediaTransfer> selected;

    for (const auto& path : paths)
        selected.push_back({library_->media_at(path), path});

    const auto result = control_.append_playlist(*playlist, selected);
    const auto* effect = std::get_if<app::ControlEffect>(&result);
    const bool applied = effect && effect->changed;
    if (!alive || !library_)
        return;

    if (applied)
        for (const auto& path : paths) {
            library_->request_metadata(path);

            if (!alive || !library_)
                return;
        }

    publish({applied ? Text::tr("%n track(s) added to playlist", nullptr,
                           static_cast<int>(effect ? effect->accepted_count : 0))
                     : Text::tr("Could not save tracks to the playlist")});
}

void DocumentCommandRouter::choose_folder()
{
    if (!library_)
        return;

    const QPointer<DocumentCommandRouter> alive{this};
    const auto path = dialogs_.folder();

    if (!alive || !library_ || !path)
        return;

    const auto result =
        app::LibraryDocuments{library_->repository(), library_->persistence()}.open_folder(*path);

    if (result.error != app::LibraryDocumentError::none) {
        publish({Text::tr("Could not save the folder workspace")});
        return;
    }

    DocumentCommandOutcome outcome;
    outcome.open_workspace = result.id;
    publish(std::move(outcome));
}

void DocumentCommandRouter::close_folder(const library::WorkspaceId& id)
{
    if (!library_)
        return;

    const auto result =
        app::LibraryDocuments{library_->repository(), library_->persistence()}.close_folder(id);

    publish({result == app::LibraryDocumentError::none ? Text::tr("Folder closed")
                                                       : Text::tr("Could not close the folder")});
}

bool DocumentCommandRouter::reorder_playlist(const library::PlaylistId& id,
    const app::PlaylistReorder& request)
{
    if (!library_)
        return false;

    const auto result = library_->playlists().reorder_entries(id, request);
    publish({result ? Text::tr("Playlist order updated")
                    : Text::tr("Could not save the playlist order")});
    return static_cast<bool>(result);
}

void DocumentCommandRouter::import_playlist()
{
    if (!library_)
        return;

    const QPointer<DocumentCommandRouter> alive{this};
    const auto path = dialogs_.file(PlayerFileChoice::import_playlist);

    if (!alive || !library_ || !path)
        return;

    const auto result =
        app::LibraryDocuments{library_->repository(), library_->persistence()}.import_m3u(*path);

    if (result.error != app::LibraryDocumentError::none) {
        publish({Text::tr("Could not import or save the M3U8 playlist")});
        return;
    }

    DocumentCommandOutcome outcome;
    outcome.message = Text::tr("M3U8 playlist imported");
    outcome.open_playlist = result.id;
    publish(std::move(outcome));
}

void DocumentCommandRouter::export_playlist(std::optional<library::PlaylistId> id)
{
    if (!library_)
        return;

    if (!id) {
        publish({Text::tr("Open a saved playlist to export")});
        return;
    }

    const QPointer<DocumentCommandRouter> alive{this};
    const auto path = dialogs_.file(PlayerFileChoice::export_playlist);

    if (!alive || !library_ || !path)
        return;

    const auto error =
        app::LibraryDocuments{library_->repository(), library_->persistence()}.export_m3u(*id,
            *path);
    publish({error == app::LibraryDocumentError::none
            ? Text::tr("M3U8 playlist exported")
            : Text::tr("Could not export the M3U8 playlist")});
}

void DocumentCommandRouter::play_saved(const library::PlaylistId& id,
    std::optional<library::PlaylistEntryId> entry)
{
    if (!library_)
        return;

    const auto result = control_.open_playlist(id, entry);
    const auto* effect = std::get_if<app::ControlEffect>(&result);
    const auto message = effect && effect->unavailable_count
        ? Text::tr("%n unavailable track(s) skipped", nullptr,
              static_cast<int>(effect->unavailable_count))
        : QString{Text::tr("opening saved playlist...")};
    publish(queue_command_outcome(result, message,
        Text::tr("The saved playlist has no playable tracks for this command"),
        playback_.open_result()));
}

void DocumentCommandRouter::clear_queue()
{
    if (!library_)
        return;

    publish(queue_command_outcome(control_.clear_queue(), {},
        Text::tr("Could not clear the play queue")));
}

void DocumentCommandRouter::rescan(const library::WorkspaceId& id, bool recursive)
{
    if (!library_)
        return;

    const auto* current = library_->repository().workspace(id);

    if (!current)
        return;

    const bool changed = current->recursive != recursive;
    const auto error =
        app::LibraryDocuments{library_->repository(), library_->persistence()}.set_recursive(id,
            recursive);

    if (error != app::LibraryDocumentError::none) {
        publish({Text::tr("Could not save the workspace settings")});
        return;
    }

    if (!changed)
        static_cast<void>(library_->scan_workspace(id, playback_.playback_extensions()));
}

void DocumentCommandRouter::execute(TrackCommand command, DocumentCommandContext context)
{
    if (!library_ || !context.document.valid() || !context.capabilities.supports(command))
        return;

    if (command == TrackCommand::reorder)
        return;

    if (command == TrackCommand::remove) {
        if (const auto* playlist = context.document.playlist()) {
            std::vector<library::PlaylistEntryId> entries;

            for (const auto& selected : context.selection)
                if (const auto* entry = std::get_if<library::PlaylistEntryId>(&selected.occurrence))
                    entries.push_back(*entry);

            if (entries.empty())
                return;

            const QPointer<DocumentCommandRouter> alive{this};
            const auto result = control_.remove_playlist_entries(*playlist, entries);
            if (!alive)
                return;
            const auto* effect = std::get_if<app::ControlEffect>(&result);
            publish({effect && effect->changed
                    ? Text::tr("%n track(s) removed from playlist", nullptr,
                          static_cast<int>(effect->accepted_count))
                    : Text::tr("Could not save the playlist removal")});

            return;
        }

        if (!context.document.is_queue())
            return;

        std::vector<engine::QueueEntryId> occurrences;
        for (const auto& selected : context.selection)
            if (const auto* id = std::get_if<engine::QueueEntryId>(&selected.occurrence))
                occurrences.push_back(*id);
        if (occurrences.empty())
            return;

        publish(queue_command_outcome(control_.remove_queue(occurrences), {},
            Text::tr("Could not remove the selected tracks")));

        return;
    }

    if (command == TrackCommand::play && context.document.is_queue()) {
        if (context.selection.empty())
            return;

        if (const auto* id =
                std::get_if<engine::QueueEntryId>(&context.selection.front().occurrence)) {
            const auto result = control_.play_queue(*id);
            publish(queue_command_outcome(result, {},
                Text::tr("Could not open the selected tracks"), playback_.open_result()));
        }

        return;
    }

    if (command == TrackCommand::play || command == TrackCommand::append ||
        command == TrackCommand::apply_order) {
        std::vector<std::filesystem::path> paths;

        if (command == TrackCommand::apply_order)
            paths = std::move(context.displayed_paths);
        else
            for (const auto& selected : context.selection)
                if (!selected.location.empty())
                    paths.push_back(selected.location);

        if (paths.empty()) {
            publish({Text::tr("Select playable tracks for this command")});
            return;
        }

        open(std::move(paths), command == TrackCommand::append);

        return;
    }

    const auto source =
        context.document.playlist() ? std::optional{*context.document.playlist()} : std::nullopt;
    const bool moving = command == TrackCommand::move;

    if (moving && !source)
        return;

    std::optional<library::PlaylistId> destination = context.active_playlist;

    if ((moving || command == TrackCommand::transfer_destination) && context.target_playlist)
        destination = context.target_playlist;
    else if (moving || command == TrackCommand::transfer_destination) {
        std::vector<PlaylistChoice> choices;

        for (const auto& playlist : library_->repository().playlists())
            if (!moving || playlist.id != *source)
                choices.push_back({playlist.id, playlist_name(playlist).toStdString()});

        const QPointer<DocumentCommandRouter> alive{this};

        destination = dialogs_.destination(choices);

        if (!alive || !library_ || !destination)
            return;
    }

    if (context.selection.empty()) {
        publish({moving ? Text::tr("Select tracks to move") : Text::tr("Select tracks to add")});
        return;
    }

    if (!destination) {
        publish({Text::tr("No active playlist. Use Add to playlist to choose a destination.")});
        return;
    }

    const QPointer<DocumentCommandRouter> alive{this};
    if (moving) {
        std::vector<library::PlaylistEntryId> entries;
        for (const auto& selected : context.selection)
            if (const auto* id = std::get_if<library::PlaylistEntryId>(&selected.occurrence))
                entries.push_back(*id);
        app::PlaylistTransfer transfer{library_->repository(), library_->playlist_destination(),
            library_->persistence()};
        const auto result = transfer.move_to(*source, *destination, entries);
        if (alive)
            publish({result.succeeded()
                    ? Text::tr("%n track(s) moved", nullptr, static_cast<int>(result.added))
                    : Text::tr("Could not save the playlist transfer")});
        return;
    }

    std::vector<app::MediaTransfer> media;
    for (const auto& selected : context.selection)
        media.push_back({selected.media, selected.location});
    const auto result = control_.append_playlist(*destination, media);
    if (!alive)
        return;
    const auto* effect = std::get_if<app::ControlEffect>(&result);
    publish({effect && effect->changed
            ? Text::tr("%n track(s) added", nullptr, static_cast<int>(effect->accepted_count))
            : Text::tr("Could not save the playlist transfer")});
}

} // namespace wiola::gui
