/**
 * @file
 * @brief Owned inspector selection snapshots and explicit playing fallback.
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

#include "metadata_edit_presentation.hpp"

#include <qt/localization/text.hpp>

namespace wiola::gui {

MetadataFileFeedback metadata_file_feedback(const app::MetadataWriteResult& result)
{
    return {result.stage, result.outcome.error, result.outcome.source_modified,
        result.outcome.detail};
}

QString metadata_file_message(const app::MetadataWriteResult& result)
{
    return metadata_file_message(metadata_file_feedback(result));
}

QString metadata_file_message(const MetadataFileFeedback& result)
{
    switch (result.stage) {
    case app::MetadataWriteStage::queued:
        return Text::tr("File write queued");
    case app::MetadataWriteStage::remuxing:
        return Text::tr("Staging file metadata; the original remains usable");
    case app::MetadataWriteStage::validating:
        return Text::tr("Validating unchanged audio");
    case app::MetadataWriteStage::ready:
        return Text::tr("Staged file validated");
    case app::MetadataWriteStage::reloading:
        return Text::tr("Replacing the file and reloading playback");
    case app::MetadataWriteStage::complete:
        return Text::tr("Saved embedded metadata to file");
    case app::MetadataWriteStage::conflicted:
        return Text::tr(
            "File changed; embedded metadata was not overwritten. Application overrides remain."
        );
    case app::MetadataWriteStage::cancelled:
        return Text::tr("File write cancelled. Application overrides remain.");
    case app::MetadataWriteStage::failed:
        if (result.source_modified)
            return QString::fromStdString(result.detail);
        if (result.error == media::MetadataWriteError::unsupported)
            return Text::tr("This format does not support the requested file edit. Application "
                            "overrides remain.");
        return Text::tr("Could not write embedded metadata. Application overrides remain. %1")
            .arg(QString::fromStdString(result.detail));
    }
    return {};
}

QString metadata_edit_message(const app::MetadataEditOutcome& outcome)
{
    switch (outcome.state) {
    case app::MetadataEditState::accepted:
        return QString{Text::tr("Application metadata updated; saving revision %1")}.arg(
            outcome.revision
        );
    case app::MetadataEditState::conflicted:
        return Text::tr("The track changed since editing started; review before applying");
    case app::MetadataEditState::failed:
        if (outcome.retained_changes)
            return QString{Text::tr("Application metadata remains in memory; revision %1 could not "
                                    "be saved. Retry saving the library.")}
                .arg(outcome.revision);
        switch (outcome.error) {
        case app::StandardMetadataError::empty_edit:
            return Text::tr("There are no metadata changes to apply");
        case app::StandardMetadataError::invalid_edit:
            return Text::tr("The metadata values are invalid");
        default:
            return Text::tr("Could not save the metadata changes");
        }
    case app::MetadataEditState::succeeded:
        if (outcome.changed == 0)
            return outcome.missing ? Text::tr("No selected tracks are available in the library")
                                   : Text::tr("No metadata changes to save");
        return outcome.missing
            ? Text::tr("Application metadata updated for %n track(s); %1 unavailable", nullptr,
                  static_cast<int>(outcome.changed))
                  .arg(outcome.missing)
            : Text::tr("Application metadata updated for %n track(s)", nullptr,
                  static_cast<int>(outcome.changed));
    }
    return {};
}

} // namespace wiola::gui
