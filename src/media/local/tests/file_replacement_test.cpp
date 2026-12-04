/**
 * @file
 * @brief Validated atomic media replacement regression tests.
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

#include <fixtures/temporary_directory.hpp>
#include <fixtures/unavailable_current_directory.hpp>
#include <wiola/media/local/file_replacement.hpp>
#include <wiola/media/local/fingerprint.hpp>

#include <gtest/gtest.h>

#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace {

using namespace wiola::media;

struct Files {
    wiola::testing::TemporaryDirectory directory;
    std::filesystem::path source, output, backup;

    Files()
        : source{directory.path() / std::filesystem::path{u8"музыка.mp3"}}
        , output{directory.path() / "staged.mp3"}
        , backup{directory.path() / "backup.mp3"}
    {
        std::ofstream{source} << "original bytes";
        std::ofstream{output} << "replacement bytes";
    }

    FileReplacementRequest request() const
    {
        return {source, output, backup, *wiola::media::fingerprint_media(source),
            *wiola::media::fingerprint_media(output)};
    }
};

TEST(FileReplacement, EveryInterruptedBoundaryLeavesKnownSourceOrVerifiedRecovery)
{
    for (const auto boundary : {FileReplacementStep::journal_created,
             FileReplacementStep::before_backup, FileReplacementStep::backup_created,
             FileReplacementStep::before_replace, FileReplacementStep::replaced}) {
        SCOPED_TRACE(static_cast<int>(boundary));

        Files files;
        const auto request = files.request();
        auto port = native_file_replacement(wiola::media::fingerprint_media,
            [&](auto step) { return step != boundary; });
        const auto result = port->replace(request);

        EXPECT_NE(result.error, FileReplacementError::none);

        const auto source = wiola::media::fingerprint_media(files.source);

        EXPECT_TRUE(source == std::optional{request.original_digest} ||
            source == std::optional{request.output_digest});

        auto recovery = native_file_replacement(wiola::media::fingerprint_media);
        const auto recovered = recovery->recover(files.source);

        EXPECT_EQ(recovered.error, FileReplacementError::none);

        const auto after = wiola::media::fingerprint_media(files.source);

        EXPECT_TRUE(after == std::optional{request.original_digest} ||
            after == std::optional{request.output_digest});

        if (std::filesystem::exists(files.backup))
            EXPECT_EQ(wiola::media::fingerprint_media(files.backup), request.original_digest);
    }
}

TEST(FileReplacement, RechecksSourceAfterBackupAndNeverOverwritesAnExternalEdit)
{
    Files files;
    const auto request = files.request();
    auto port = native_file_replacement(wiola::media::fingerprint_media, [&](auto step) {
        if (step == FileReplacementStep::before_replace)
            std::ofstream{files.source, std::ios::app} << "external";
        return true;
    });
    const auto result = port->replace(request);

    EXPECT_EQ(result.error, FileReplacementError::conflict);
    EXPECT_FALSE(result.source_modified);

    const auto external = wiola::media::fingerprint_media(files.source);

    EXPECT_NE(external, request.original_digest);
    EXPECT_NE(external, request.output_digest);
    EXPECT_EQ(port->recover(files.source).error, FileReplacementError::recovery_required);
    EXPECT_EQ(wiola::media::fingerprint_media(files.source), external);
}

TEST(FileReplacement, ExistingBackupsAndUnknownOperationRecordsRemainIntact)
{
    Files files;
    const auto request = files.request();

    std::ofstream{files.backup} << "previous backup";

    const auto backup = wiola::media::fingerprint_media(files.backup);
    auto port = native_file_replacement(wiola::media::fingerprint_media);

    EXPECT_EQ(port->replace(request).error, FileReplacementError::recovery_required);
    EXPECT_EQ(wiola::media::fingerprint_media(files.backup), backup);

    auto journal = files.source;
    journal += ".wiola-replacement";
    std::ofstream{journal} << "wiola-replacement 999\n";
    EXPECT_EQ(port->recover(files.source).error, FileReplacementError::recovery_required);
    EXPECT_TRUE(std::filesystem::exists(journal));
    EXPECT_EQ(wiola::media::fingerprint_media(files.source), request.original_digest);
}
#ifndef _WIN32
TEST(FileReplacement, MissingSourceRecoversOnlyFromVerifiedBackupAndPreservesPermissions)
{
    Files files;
    const auto request = files.request();
    auto port = native_file_replacement(wiola::media::fingerprint_media,
        [](auto step) { return step != FileReplacementStep::backup_created; });

    EXPECT_NE(port->replace(request).error, FileReplacementError::none);
    ASSERT_TRUE(std::filesystem::exists(files.backup));

    std::filesystem::remove(files.source);

    auto recovery = native_file_replacement(wiola::media::fingerprint_media);
    const auto result = recovery->recover(files.source);

    EXPECT_TRUE(result.recovered);
    EXPECT_EQ(result.error, FileReplacementError::none);
    EXPECT_EQ(wiola::media::fingerprint_media(files.source), request.original_digest);
    EXPECT_TRUE(std::filesystem::exists(files.backup));

    Files committed;
    const auto permissions =
        std::filesystem::perms::owner_read | std::filesystem::perms::owner_write;
    std::filesystem::permissions(committed.source, permissions);
    EXPECT_EQ(recovery->replace(committed.request()).error, FileReplacementError::none);
    EXPECT_EQ(std::filesystem::status(committed.source).permissions(), permissions);
}
#endif
TEST(FileReplacement, OversizedRecoveryRecordIsRejectedWithoutChangingAnyFile)
{
    Files files;
    const auto request = files.request();
    auto journal = files.source;
    journal += ".wiola-replacement";
    std::ofstream{journal} << std::string(64 * 1024 + 1, 'x');

    auto port = native_file_replacement(wiola::media::fingerprint_media);

    EXPECT_EQ(port->recover(files.source).error, FileReplacementError::recovery_required);
    EXPECT_EQ(wiola::media::fingerprint_media(files.source), request.original_digest);
    EXPECT_EQ(wiola::media::fingerprint_media(files.output), request.output_digest);
}

TEST(FileReplacement, InvalidRequestsAndChangedOutputsNeverModifyTheOriginal)
{
    Files files;
    auto port = native_file_replacement(wiola::media::fingerprint_media);
    EXPECT_THROW(native_file_replacement({}), std::invalid_argument);
    const auto original = files.request();
    auto invalid = original;
    invalid.output = invalid.source;
    EXPECT_EQ(port->replace(invalid).error, FileReplacementError::conflict);
    invalid = original;
    invalid.original_digest.clear();
    EXPECT_EQ(port->replace(invalid).error, FileReplacementError::conflict);

    std::ofstream{files.output, std::ios::app} << "external edit";
    EXPECT_EQ(port->replace(original).error, FileReplacementError::conflict);
    EXPECT_EQ(wiola::media::fingerprint_media(files.source), original.original_digest);
    EXPECT_EQ(port->recover(files.source).error, FileReplacementError::none);
}

TEST(FileReplacement, ExistingJournalAndRefusedCommitRetainRecoverableSourceBytes)
{
    Files files;
    auto port = native_file_replacement(wiola::media::fingerprint_media);
    const auto request = files.request();
    auto journal = files.source;
    journal += ".wiola-replacement";
    std::ofstream{journal} << "unfinished operation";
    EXPECT_EQ(port->replace(request).error, FileReplacementError::recovery_required);
    std::filesystem::remove(journal);

    const auto result = port->replace(request, [] { return false; });
    EXPECT_EQ(result.error, FileReplacementError::cancelled);
    EXPECT_FALSE(result.source_modified);
    EXPECT_EQ(wiola::media::fingerprint_media(files.source), request.original_digest);
    EXPECT_EQ(port->recover(files.source).error, FileReplacementError::none);
}

TEST(FileReplacement, TruncatedTrailingAndAliasedRecoveryRecordsRemainUntouched)
{
    Files files;
    auto port = native_file_replacement(wiola::media::fingerprint_media);
    const auto request = files.request();
    auto journal = files.source;
    journal += ".wiola-replacement";
    const auto utf8 = [](const auto& path) {
        const auto bytes = std::filesystem::absolute(path).u8string();
        return std::string(bytes.begin(), bytes.end());
    };
    std::ostringstream encoded;
    encoded << "wiola-replacement 1\n"
            << std::quoted(utf8(request.source)) << '\n'
            << std::quoted(utf8(request.output)) << '\n'
            << std::quoted(utf8(request.backup)) << '\n'
            << std::quoted(request.original_digest) << '\n'
            << std::quoted(request.output_digest) << '\n';
    auto aliased = encoded.str();
    const auto output = utf8(request.output);
    aliased.replace(aliased.find(output), output.size(), utf8(request.source));
    for (const auto& malformed : {std::string{"wiola-replacement 1\n\"truncated\""},
             encoded.str() + "unexpected trailing data", aliased}) {
        std::ofstream{journal} << malformed;
        EXPECT_EQ(port->recover(files.source).error, FileReplacementError::recovery_required);
        EXPECT_EQ(wiola::media::fingerprint_media(files.source), request.original_digest);
        EXPECT_EQ(wiola::media::fingerprint_media(files.output), request.output_digest);
        EXPECT_TRUE(std::filesystem::exists(journal));
    }
}

TEST(FileReplacement, DisappearingStagedFileAndJournalRacesFailBeforeChangingTheSource)
{
    for (const bool journal_race : {false, true}) {
        SCOPED_TRACE(journal_race);
        Files files;
        const auto request = files.request();
        auto journal = files.source;
        journal += ".wiola-replacement";
        auto port = native_file_replacement([&](const auto& path) {
            auto digest = fingerprint_media(path);

            if (path == files.output) {
                if (journal_race)
                    std::filesystem::create_directory(journal);
                else
                    std::filesystem::remove(files.output);
            }

            return digest;
        });

        const auto result = port->replace(request);
        EXPECT_EQ(result.error, FileReplacementError::io);
        EXPECT_FALSE(result.source_modified);
        EXPECT_EQ(fingerprint_media(files.source), request.original_digest);
        EXPECT_FALSE(std::filesystem::exists(files.backup));
    }
}

#ifndef _WIN32
TEST(FileReplacement, BackupRacesReportFailureAndRetainTheOperationRecord)
{
    enum class Race {
        source_removed,
        output_removed,
        backup_occupied,
    };

    for (const auto race : {Race::source_removed, Race::output_removed, Race::backup_occupied}) {
        SCOPED_TRACE(static_cast<int>(race));
        Files files;
        const auto request = files.request();
        auto port = native_file_replacement(fingerprint_media, [&](auto step) {
            if (step == FileReplacementStep::before_backup) {
                switch (race) {
                case Race::source_removed:
                    std::filesystem::remove(files.source);
                    break;
                case Race::output_removed:
                    std::filesystem::remove(files.output);
                    break;
                case Race::backup_occupied:
                    std::ofstream{files.backup} << "external backup";
                    break;
                }
            }

            return true;
        });

        const auto result = port->replace(request);
        EXPECT_EQ(result.error, FileReplacementError::io);
        EXPECT_FALSE(result.source_modified);
        EXPECT_TRUE(std::filesystem::exists(result.journal));

        if (race != Race::source_removed)
            EXPECT_EQ(fingerprint_media(files.source), request.original_digest);
    }
}
#endif

TEST(FileReplacement, CleanupFailureAfterCommitRetainsTheVerifiedBackup)
{
    Files files;
    const auto request = files.request();
    auto journal = files.source;
    journal += ".wiola-replacement";
    auto port = native_file_replacement(fingerprint_media, [&](auto step) {
        if (step == FileReplacementStep::replaced) {
            std::filesystem::remove(journal);
            std::filesystem::create_directory(journal);
            std::ofstream{journal / "external"} << "keep";
        }

        return true;
    });

    const auto result = port->replace(request);
    EXPECT_EQ(result.error, FileReplacementError::io);
    EXPECT_TRUE(result.source_modified);
    EXPECT_EQ(fingerprint_media(files.source), request.output_digest);
    EXPECT_EQ(fingerprint_media(files.backup), request.original_digest);
    EXPECT_TRUE(std::filesystem::exists(journal / "external"));
}

TEST(FileReplacement, FailedRecoveryVerificationRetainsBackupAndJournalForReview)
{
    Files files;
    const auto request = files.request();
    auto interrupted = native_file_replacement(fingerprint_media,
        [](auto step) { return step != FileReplacementStep::before_replace; });
    const auto pending = interrupted->replace(request);
    ASSERT_NE(pending.error, FileReplacementError::none);

    // Windows creates its native backup at commit; model the same interrupted recovery state.
    if (!std::filesystem::exists(files.backup))
        std::filesystem::copy_file(files.source, files.backup);

    std::filesystem::remove(files.source);
    auto port = native_file_replacement([&](const auto& path) -> std::optional<std::string> {
        if (path == files.source)
            return {};

        return fingerprint_media(path);
    });

    const auto result = port->recover(files.source);
    EXPECT_EQ(result.error, FileReplacementError::recovery_required);
    EXPECT_FALSE(result.recovered);
    EXPECT_EQ(fingerprint_media(files.backup), request.original_digest);
    EXPECT_TRUE(std::filesystem::exists(pending.journal));
}

TEST(FileReplacement, RecoveryDoesNotDeleteAStagedPathReplacedByANonemptyDirectory)
{
    Files files;
    const auto request = files.request();
    auto interrupted = native_file_replacement(fingerprint_media,
        [](auto step) { return step != FileReplacementStep::journal_created; });
    const auto pending = interrupted->replace(request);
    ASSERT_NE(pending.error, FileReplacementError::none);

    std::filesystem::remove(files.output);
    std::filesystem::create_directory(files.output);
    std::ofstream{files.output / "external"} << "keep";

    auto port = native_file_replacement([&](const auto& path) {
        if (path == files.output)
            return std::optional{request.output_digest};

        return fingerprint_media(path);
    });
    const auto result = port->recover(files.source);

    EXPECT_EQ(result.error, FileReplacementError::io);
    EXPECT_FALSE(result.recovered);
    EXPECT_EQ(fingerprint_media(files.source), request.original_digest);
    EXPECT_TRUE(std::filesystem::exists(pending.journal));
    EXPECT_TRUE(std::filesystem::exists(files.output / "external"));
}

#ifndef _WIN32
TEST(FileReplacement, UnavailableCurrentDirectoryRejectsRelativeRequestsWithoutLosingFiles)
{
    Files files;
    auto request = files.request();
    const auto accepted = request;
    auto port = native_file_replacement(fingerprint_media);

    {
        wiola::testing::UnavailableCurrentDirectory unavailable;
        request.source = "relative.mp3";
        EXPECT_EQ(port->replace(request).error, FileReplacementError::conflict);
        const auto recovery = port->recover("relative.mp3");
        EXPECT_EQ(recovery.error, FileReplacementError::io);
        EXPECT_FALSE(recovery.recovered);
    }

    EXPECT_EQ(fingerprint_media(files.source), accepted.original_digest);
    EXPECT_EQ(fingerprint_media(files.output), accepted.output_digest);
}
#endif

#ifndef _WIN32
TEST(FileReplacement, RecoveryLookupErrorsRetainFilesWithoutClaimingSuccessfulRecovery)
{
    Files files;
    const auto request = files.request();
    const auto link = files.directory.path() / "loop";
    std::filesystem::create_symlink("loop", link);
    auto port = native_file_replacement(fingerprint_media);
    const auto result = port->recover(link / "source.mp3");
    EXPECT_EQ(result.error, FileReplacementError::io);
    EXPECT_FALSE(result.recovered);
    EXPECT_EQ(fingerprint_media(files.source), request.original_digest);
    EXPECT_EQ(fingerprint_media(files.output), request.output_digest);
}

TEST(FileReplacement, StagedFileDisappearingAtNativeCommitLeavesTheOriginalAndBackup)
{
    Files files;
    const auto request = files.request();
    bool committing{};
    auto port = native_file_replacement(
        [&](const auto& path) {
            const auto digest = fingerprint_media(path);
            if (path == files.output && committing)
                std::filesystem::remove(files.output);
            return digest;
        },
        [&](auto step) {
            committing = step == FileReplacementStep::before_replace;
            return true;
        }
    );
    const auto result = port->replace(request);
    EXPECT_EQ(result.error, FileReplacementError::io);
    EXPECT_FALSE(result.source_modified);
    EXPECT_EQ(fingerprint_media(files.source), request.original_digest);
    EXPECT_EQ(fingerprint_media(files.backup), request.original_digest);
    EXPECT_TRUE(std::filesystem::exists(result.journal));
}
#endif

} // namespace
