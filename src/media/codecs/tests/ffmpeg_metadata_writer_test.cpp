/**
 * @file
 * @brief Transactional metadata remux writer regression tests.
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
#include <media/codecs/ffmpeg/metadata.hpp>
#include <media/codecs/ffmpeg/metadata_writer.hpp>
#include <wiola/media/codecs/ffmpeg/composition.hpp>

#include <gtest/gtest.h>

extern "C" {
#include <libavutil/error.h>
}

#include <cerrno>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {

using wiola::media::MetadataWriteError;
using wiola::media::MetadataWriteState;

std::filesystem::path fixture(const char* name)
{
    return std::filesystem::path{WIOLA_TEST_DATA_DIR} / name;
}

std::vector<char> bytes(const std::filesystem::path& path)
{
    std::ifstream input{path, std::ios::binary};

    return {std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{}};
}

wiola::media::MetadataWriteRequest title_request()
{
    wiola::media::MetadataWriteRequest request;
    request.overrides.title = "Changed";

    return request;
}

TEST(MetadataRemux, WritesRequestedFieldsWithoutChangingTheSource)
{
    wiola::testing::TemporaryDirectory directory;
    const auto output = directory.path() / "wiola-remux.mp3";
    const auto original = bytes(fixture("tone.mp3"));

    wiola::media::MetadataWriteRequest request;
    request.overrides.title = "Remuxed";
    request.overrides.artist = "Artist";
    request.overrides.track_number = 7;

    const auto outcome = wiola::codec::ffmpeg::remux_metadata(fixture("tone.mp3"), output, request);

    ASSERT_EQ(outcome.state, MetadataWriteState::written) << outcome.detail;
    EXPECT_EQ(outcome.error, MetadataWriteError::none);
    EXPECT_FALSE(outcome.source_modified);
    EXPECT_EQ(bytes(fixture("tone.mp3")), original);

    const auto metadata = wiola::codec::ffmpeg::read_metadata(output);

    ASSERT_TRUE(metadata) << metadata.error().detail;
    EXPECT_EQ(metadata->track.title, "Remuxed");
    EXPECT_EQ(metadata->track.artist, "Artist");
    EXPECT_EQ(metadata->track.track_number, 7);
}

TEST(MetadataRemux, NeverOverwritesExistingOutputOrTheSource)
{
    wiola::testing::TemporaryDirectory directory;
    const auto output = directory.path() / "wiola-remux-existing.mp3";
    {
        std::ofstream existing{output};
        existing << "keep";
    }

    wiola::media::MetadataWriteRequest request;
    request.overrides.title = "Changed";

    auto outcome = wiola::codec::ffmpeg::remux_metadata(fixture("tone.mp3"), output, request);

    EXPECT_EQ(outcome.state, MetadataWriteState::failed);
    EXPECT_EQ(outcome.error, MetadataWriteError::invalid_output);

    const std::vector<char> expected{'k', 'e', 'e', 'p'};

    EXPECT_EQ(bytes(output), expected);

    const auto original = bytes(fixture("tone.mp3"));

    outcome =
        wiola::codec::ffmpeg::remux_metadata(fixture("tone.mp3"), fixture("tone.mp3"), request);
    EXPECT_EQ(outcome.error, MetadataWriteError::invalid_edit);
    EXPECT_EQ(bytes(fixture("tone.mp3")), original);
}

TEST(MetadataRemux, EmptyAndCancelledRequestsLeaveNoPartialOutput)
{
    wiola::testing::TemporaryDirectory directory;
    const auto output = directory.path() / "wiola-remux-empty.mp3";

    auto outcome = wiola::codec::ffmpeg::remux_metadata(fixture("tone.mp3"), output, {});

    EXPECT_EQ(outcome.state, MetadataWriteState::unchanged);
    EXPECT_FALSE(std::filesystem::exists(output));

    std::stop_source stop;
    stop.request_stop();

    wiola::media::OperationContext context{.stop = stop.get_token(), .deadline = {}};

    wiola::media::MetadataWriteRequest request;
    request.overrides.title = "Changed";
    outcome = wiola::codec::ffmpeg::remux_metadata(fixture("tone.mp3"), output, request, context);

    EXPECT_EQ(outcome.state, MetadataWriteState::failed);
    EXPECT_EQ(outcome.error, MetadataWriteError::cancelled);
    EXPECT_FALSE(std::filesystem::exists(output));
}

TEST(MetadataRemux, RejectsMalformedMp3WithoutLeavingOutput)
{
    wiola::testing::TemporaryDirectory directory;
    const auto input = directory.path() / "wiola-remux-malformed.mp3";
    const auto output = directory.path() / "wiola-remux-malformed-output.mp3";
    {
        std::ofstream malformed{input, std::ios::binary};
        malformed << "not an MP3";
    }

    const auto original = bytes(input);
    wiola::media::MetadataWriteRequest request;
    request.overrides.title = "Changed";

    const auto outcome = wiola::codec::ffmpeg::remux_metadata(input, output, request);

    EXPECT_EQ(outcome.state, MetadataWriteState::failed);
    EXPECT_FALSE(outcome.source_modified);
    EXPECT_EQ(bytes(input), original);
    EXPECT_FALSE(std::filesystem::exists(output));
}

} // namespace

TEST(MetadataRemux, InterruptedAndDiskFullWritesRemovePartialOutput)
{
    wiola::testing::TemporaryDirectory directory;
    const auto cancelled_output = directory.path() / "wiola-remux-interrupted.mp3";
    const auto full_output = directory.path() / "wiola-remux-disk-full.mp3";

    std::stop_source stop;
    wiola::media::OperationContext context{.stop = stop.get_token(), .deadline = {}};
    wiola::codec::ffmpeg::MetadataRemuxHooks interruption;
    interruption.after_packet = [&stop] {
        stop.request_stop();
        return 0;
    };

    auto outcome = wiola::codec::ffmpeg::remux_metadata(fixture("tone.mp3"), cancelled_output,
        title_request(), context, interruption);

    EXPECT_EQ(outcome.state, MetadataWriteState::failed);
    EXPECT_EQ(outcome.error, MetadataWriteError::cancelled);
    EXPECT_FALSE(std::filesystem::exists(cancelled_output));

    wiola::codec::ffmpeg::MetadataRemuxHooks disk_full;
    disk_full.after_packet = [] {
        return AVERROR(ENOSPC);
    };
    outcome = wiola::codec::ffmpeg::remux_metadata(fixture("tone.mp3"), full_output,
        title_request(), {}, disk_full);

    EXPECT_EQ(outcome.state, MetadataWriteState::failed);
    EXPECT_EQ(outcome.error, MetadataWriteError::io);
    EXPECT_FALSE(outcome.source_modified);
    EXPECT_FALSE(std::filesystem::exists(full_output));
}

TEST(FormatWriteCapabilities, OnlyQualifiedFormatsExposeWritableFields)
{
    const wiola::codec::MediaBackendRegistry registry{wiola::codec::ffmpeg::make_registry()};
    std::size_t formats = 0;

    for (const wiola::codec::Backend& backend : registry.backends()) {
        for (const wiola::codec::Format& format : backend.formats) {
            ++formats;

            const bool qualified = format.name == "MPEG audio Layer III" || format.name == "FLAC" ||
                format.name == "MP4/M4A AAC-LC/ALAC" || format.name == "Ogg Vorbis/Opus";

            EXPECT_EQ(format.metadata_writes.any(), qualified) << format.name;
        }
    }

    EXPECT_GE(formats, 17U);

    for (const char* name :
        {"track.MP3", "track.FLAC", "track.M4A", "track.MP4", "track.OGG", "track.OPUS"}) {
        const auto capabilities = registry.metadata_write_capabilities(name);
        EXPECT_TRUE(capabilities.title && capabilities.artist && capabilities.album &&
            capabilities.genre && capabilities.year && capabilities.comment &&
            capabilities.composer && capabilities.track_number && capabilities.disc_number);
    }

    EXPECT_FALSE(registry.metadata_write_capabilities("track.mp2").any());
}

TEST(MetadataRemux, UnwritableDestinationsAndUnavailableMuxersDoNotChangeTheSource)
{
    wiola::testing::TemporaryDirectory directory;
    const auto source = fixture("tone.mp3");
    const auto original = bytes(source);
    const auto missing_parent = directory.path() / "absent" / "output.mp3";
    auto outcome = wiola::codec::ffmpeg::remux_metadata(source, missing_parent, title_request());
    EXPECT_EQ(outcome.state, MetadataWriteState::failed);
    EXPECT_EQ(outcome.error, MetadataWriteError::io);
    EXPECT_FALSE(outcome.source_modified);
    EXPECT_EQ(bytes(source), original);

    const auto output = directory.path() / "no-muxer.unknown";
    outcome = wiola::codec::ffmpeg::remux_metadata(fixture("tone-lc.aac"), output, title_request());
    EXPECT_EQ(outcome.state, MetadataWriteState::failed);
    EXPECT_EQ(outcome.error, MetadataWriteError::invalid_output);
    EXPECT_FALSE(std::filesystem::exists(output));
}

#ifndef _WIN32
TEST(MetadataRemux, FilesystemLookupErrorsAreReturnedBeforeOpeningTheSource)
{
    wiola::testing::TemporaryDirectory directory;
    const auto link = directory.path() / "loop";
    std::filesystem::create_symlink("loop", link);
    const auto source = fixture("tone.mp3");
    const auto original = bytes(source);
    const auto outcome =
        wiola::codec::ffmpeg::remux_metadata(source, link / "output.mp3", title_request());
    EXPECT_EQ(outcome.state, MetadataWriteState::failed);
    EXPECT_EQ(outcome.error, MetadataWriteError::io);
    EXPECT_FALSE(outcome.source_modified);
    EXPECT_EQ(bytes(source), original);
}
#endif
