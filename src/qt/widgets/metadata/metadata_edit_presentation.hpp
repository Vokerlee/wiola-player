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

#pragma once

#include <app/metadata/metadata_write_job.hpp>
#include <wiola/app/metadata/metadata_edit_service.hpp>

#include <QString>

#include <string>

namespace wiola::gui {

/// Owned display facts only: retaining feedback must never retain a staged file or write job.
struct MetadataFileFeedback {
    app::MetadataWriteStage stage{app::MetadataWriteStage::failed};
    media::MetadataWriteError error{media::MetadataWriteError::none};
    bool source_modified{};
    std::string detail;
};

[[nodiscard]] MetadataFileFeedback metadata_file_feedback(const app::MetadataWriteResult& result);
[[nodiscard]] QString metadata_file_message(const MetadataFileFeedback& feedback);

[[nodiscard]] QString metadata_file_message(const app::MetadataWriteResult& result);
[[nodiscard]] QString metadata_edit_message(const app::MetadataEditOutcome& outcome);

} // namespace wiola::gui
