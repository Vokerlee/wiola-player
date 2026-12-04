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

#include <app/metadata/media_replacement.hpp>
#include <fakes/decoder.hpp>
#include <fakes/provider.hpp>
#include <fixtures/temporary_directory.hpp>
#include <media/codecs/ffmpeg/metadata.hpp>
#include <media/codecs/ffmpeg/metadata_writer.hpp>
#include <wiola/media/audio_decoder.hpp>
#include <wiola/media/codecs/ffmpeg/composition.hpp>
#include <wiola/media/local/fingerprint.hpp>
#include <wiola/media/local/resource.hpp>

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <vector>

namespace {

std::filesystem::path temporary(const char* name)
{
    const auto path = std::filesystem::temp_directory_path() / name;
    std::filesystem::remove(path);

    return path;
}

struct Cleanup {
    std::vector<std::filesystem::path> paths;

    ~Cleanup()
    {
        for (const auto& path : paths)
            std::filesystem::remove(path);
    }
};

std::vector<char> bytes(const std::filesystem::path& path)
{
    std::ifstream input{path, std::ios::binary};
    return {std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{}};
}

wiola::media::MetadataWriteRequest title_request()
{
    wiola::media::MetadataWriteRequest request;
    request.overrides.title = "Replaced title";

    return request;
}

TEST(MediaReplacement, ValidatesAndCommitsWhileRetainingTheOriginal)
{
    const auto source = temporary("wiola-replacement.mp3");
    const auto output = temporary("wiola-replacement-output.mp3");
    auto backup = source;
    backup += ".wiola-backup";

    Cleanup cleanup{
        {source, output, backup}
    };

    std::filesystem::copy_file(std::filesystem::path{WIOLA_TEST_DATA_DIR} / "tone.mp3", source);

    const auto original = bytes(source);
    const auto expected = wiola::media::fingerprint_media(source);

    ASSERT_TRUE(expected);

    ASSERT_EQ(wiola::codec::ffmpeg::remux_metadata(source, output, title_request()).state,
        wiola::media::MetadataWriteState::written);

    auto provider{wiola::codec::ffmpeg::make_provider()};
    auto replacement = wiola::media::native_file_replacement(wiola::media::fingerprint_media);
    const auto outcome =
        wiola::app::commit_media_replacement(source, output, *provider, *replacement, *expected);

    ASSERT_EQ(outcome.state, wiola::media::MetadataWriteState::written) << outcome.detail;
    EXPECT_TRUE(outcome.source_modified);
    EXPECT_FALSE(std::filesystem::exists(output));
    EXPECT_EQ(bytes(backup), original);

    const auto metadata = wiola::codec::ffmpeg::read_metadata(source);

    ASSERT_TRUE(metadata);
    EXPECT_EQ(metadata->track.title, "Replaced title");
}

TEST(MediaReplacement, RejectsInvalidOutputWithoutChangingTheSource)
{
    const auto source = temporary("wiola-invalid-replacement.mp3");
    const auto output = temporary("wiola-invalid-replacement-output.mp3");
    auto backup = source;
    backup += ".wiola-backup";

    Cleanup cleanup{
        {source, output, backup}
    };

    std::filesystem::copy_file(std::filesystem::path{WIOLA_TEST_DATA_DIR} / "tone.mp3", source);

    const auto original = bytes(source);
    {
        std::ofstream invalid{output, std::ios::binary};
        invalid << "invalid media";
    }

    auto provider{wiola::codec::ffmpeg::make_provider()};
    auto replacement = wiola::media::native_file_replacement(wiola::media::fingerprint_media);
    const auto outcome =
        wiola::app::commit_media_replacement(source, output, *provider, *replacement);

    EXPECT_EQ(outcome.state, wiola::media::MetadataWriteState::failed);
    EXPECT_EQ(outcome.error, wiola::media::MetadataWriteError::invalid_output);
    EXPECT_FALSE(outcome.source_modified);
    EXPECT_EQ(bytes(source), original);
    EXPECT_FALSE(std::filesystem::exists(output));
    EXPECT_FALSE(std::filesystem::exists(backup));
}

TEST(MediaReplacement, RejectsAnExternalEditBeforeCommit)
{
    const auto source = temporary("wiola-conflicted-replacement.mp3");
    const auto output = temporary("wiola-conflicted-replacement-output.mp3");
    auto backup = source;
    backup += ".wiola-backup";

    Cleanup cleanup{
        {source, output, backup}
    };

    std::filesystem::copy_file(std::filesystem::path{WIOLA_TEST_DATA_DIR} / "tone.mp3", source);

    const auto expected = wiola::media::fingerprint_media(source);

    ASSERT_TRUE(expected);
    ASSERT_EQ(wiola::codec::ffmpeg::remux_metadata(source, output, title_request()).state,
        wiola::media::MetadataWriteState::written);

    {
        std::ofstream changed{source, std::ios::app};
        changed << "external edit";
    }

    const auto changed = bytes(source);

    auto provider{wiola::codec::ffmpeg::make_provider()};
    auto replacement = wiola::media::native_file_replacement(wiola::media::fingerprint_media);
    const auto outcome =
        wiola::app::commit_media_replacement(source, output, *provider, *replacement, *expected);

    EXPECT_EQ(outcome.state, wiola::media::MetadataWriteState::failed);
    EXPECT_EQ(outcome.error, wiola::media::MetadataWriteError::conflicted);
    EXPECT_FALSE(outcome.source_modified);
    EXPECT_EQ(bytes(source), changed);
    EXPECT_FALSE(std::filesystem::exists(backup));
}

class ValidationDecoder final : public wiola::media::AudioDecoder {
public:
    explicit ValidationDecoder(std::function<
        wiola::media::Result<wiola::media::DecodeOutcome>(std::span<float>, wiola::pcm::Frames)>
            decode)
        : AudioDecoder{wiola::pcm::StreamSpec{}, wiola::pcm::Frames{5000}}
        , decode_{std::move(decode)}
    {
    }

private:
    wiola::media::Result<wiola::media::DecodeOutcome> decode(std::span<float> output,
        wiola::pcm::Frames frames) override
    {
        return decode_(output, frames);
    }

    wiola::media::Result<wiola::media::SeekOutcome> seek_frame(wiola::pcm::Frames frame) override
    {
        return wiola::media::SeekOutcome{frame, frame, true};
    }

    std::function<wiola::media::Result<wiola::media::DecodeOutcome>(std::span<float>,
        wiola::pcm::Frames)>
        decode_;
};

TEST(MediaReplacement, DecodeFailuresAndCancellationDuringComparisonNeverAdmitAReplacement)
{
    using namespace wiola;
    enum class Failure {
        source_read,
        output_read,
        cancelled,
        missing_output,
    };
    for (const auto failure :
        {Failure::source_read, Failure::output_read, Failure::cancelled, Failure::missing_output}) {
        wiola::testing::TemporaryDirectory directory;
        const auto source = directory.path() / "source.bin",
                   output = directory.path() / "output.bin";
        std::ofstream{source} << "source";
        std::ofstream{output} << "output";
        const auto original = media::fingerprint_media(source);
        std::stop_source cancellation;
        auto provider = wiola::testing::FakeMediaProvider::decoder_only(
            [&](const auto& resource, const auto&) -> media::DecoderOpenResult {
                const bool source_decoder = media::local_path(resource).value() == source;
                return std::unique_ptr<media::AudioDecoder>{std::make_unique<ValidationDecoder>(
                    [&, source_decoder](std::span<float> samples,
                        pcm::Frames frames) -> media::Result<media::DecodeOutcome> {
                        if ((failure == Failure::source_read && source_decoder) ||
                            (failure == Failure::output_read && !source_decoder))
                            return media::unexpected{
                                media::Error{.category = media::ErrorCategory::read_failed,
                                             .detail = "decode failed"}
                            };
                        if (failure == Failure::missing_output && !source_decoder)
                            std::filesystem::remove(output);
                        if (failure == Failure::cancelled)
                            cancellation.request_stop();
                        std::fill(samples.begin(), samples.end(), 0);
                        return media::DecodeOutcome{.frames = frames};
                    }
                )};
            }
        );
        const auto result = app::prepare_media_replacement(source, output, *provider, {},
            {.stop = cancellation.get_token(), .deadline = {}});
        EXPECT_FALSE(result.prepared);
        EXPECT_EQ(result.failure.error,
            failure == Failure::cancelled ? media::MetadataWriteError::cancelled
                                          : media::MetadataWriteError::invalid_output);
        EXPECT_FALSE(result.failure.source_modified);
        EXPECT_EQ(media::fingerprint_media(source), original);
    }
}

} // namespace

TEST(MediaReplacement, LockedSourceDoesNotReachTheCommit)
{
    const auto source = temporary("wiola-locked-replacement.mp3");
    const auto output = temporary("wiola-locked-replacement-output.mp3");
    auto backup = source;
    backup += ".wiola-backup";

    Cleanup cleanup{
        {source, output, backup}
    };

    std::filesystem::copy_file(std::filesystem::path{WIOLA_TEST_DATA_DIR} / "tone.mp3", source);

    const auto original = bytes(source);

    ASSERT_EQ(wiola::codec::ffmpeg::remux_metadata(source, output, title_request()).state,
        wiola::media::MetadataWriteState::written);

    auto provider{wiola::codec::ffmpeg::make_provider()};
    auto replacement = wiola::media::native_file_replacement(wiola::media::fingerprint_media);
    wiola::app::MediaReplacementHooks hooks;
    hooks.before_commit = [] {
        return false;
    };

    const auto outcome = wiola::app::commit_media_replacement(source, output, *provider,
        *replacement, {}, {}, hooks);

    EXPECT_EQ(outcome.state, wiola::media::MetadataWriteState::failed);
    EXPECT_EQ(outcome.error, wiola::media::MetadataWriteError::io);
    EXPECT_FALSE(outcome.source_modified);
    EXPECT_EQ(bytes(source), original);
    EXPECT_FALSE(std::filesystem::exists(backup));
}

namespace {

class ChunkDecoder final : public wiola::media::AudioDecoder {
public:
    explicit ChunkDecoder(std::size_t chunk, bool changed)
        : AudioDecoder{wiola::pcm::StreamSpec{}, wiola::pcm::Frames{3000}}
        , chunk_{chunk}
        , changed_{changed}
    {
    }

protected:
    wiola::media::Result<wiola::media::DecodeOutcome> decode(std::span<float> output,
        wiola::pcm::Frames requested) override
    {
        const auto count = wiola::pcm::Frames{std::min(requested.count(), chunk_)};
        const auto start = spec().samples_per(position_frames());

        for (std::size_t i = 0; i < spec().samples_per(count); ++i)
            output[i] = static_cast<float>((start + i) % 17) / 17.0F;

        if (changed_ && start == 0)
            output[0] = 100.0F;

        return wiola::media::DecodeOutcome{.frames = count};
    }

    wiola::media::Result<wiola::media::SeekOutcome> seek_frame(wiola::pcm::Frames frame) override
    {
        return wiola::media::SeekOutcome{frame, frame, true};
    }

private:
    std::size_t chunk_;
    bool changed_;
};

class ChunkAsset final : public wiola::media::MediaAsset {
public:
    ChunkAsset(std::size_t chunk, bool changed)
        : chunk_{chunk}
        , changed_{changed}
    {
    }

    wiola::media::Result<wiola::media::MediaInfo>
    inspect(const wiola::media::OperationContext&) override
    {
        return wiola::media::MediaInfo{};
    }

    wiola::media::Result<wiola::media::Metadata>
    read_metadata(const wiola::media::OperationContext&) override
    {
        return wiola::media::Metadata{};
    }

    wiola::media::Result<std::unique_ptr<wiola::media::AudioDecoder>>
    create_decoder(const wiola::media::OperationContext&) override
    {
        return std::unique_ptr<wiola::media::AudioDecoder>{
            std::make_unique<ChunkDecoder>(chunk_, changed_)};
    }

private:
    std::size_t chunk_;
    bool changed_;
};

class ChunkProvider final : public wiola::media::MediaProvider {
public:
    std::filesystem::path source;
    bool changed{};

    wiola::media::Result<std::unique_ptr<wiola::media::MediaAsset>> open(
        const wiola::media::ResourceReference& resource, const wiola::media::OperationContext&
    ) override
    {
        const auto path{wiola::media::local_path(resource).value()};
        return std::unique_ptr<wiola::media::MediaAsset>{
            std::make_unique<ChunkAsset>(path == source ? 137 : 701, path != source && changed)};
    }

    std::vector<std::string> playback_extensions() const override { return {}; }
};

TEST(MediaReplacement, ComparesOrderedSamplesAcrossDifferentDecoderBlockBoundaries)
{
    const auto source = temporary("wiola-variable-source.bin"),
               output = temporary("wiola-variable-output.bin");
    Cleanup cleanup{
        {source, output}
    };

    std::ofstream{source} << "source";
    std::ofstream{output} << "output";

    ChunkProvider provider;
    provider.source = source;
    EXPECT_TRUE(wiola::app::prepare_media_replacement(source, output, provider).prepared);

    provider.changed = true;

    const auto invalid = wiola::app::prepare_media_replacement(source, output, provider);

    EXPECT_FALSE(invalid.prepared);
    EXPECT_EQ(invalid.failure.error, wiola::media::MetadataWriteError::invalid_output);
}

TEST(MediaReplacement, RechecksCapturedSourceImmediatelyBeforePreparedCommit)
{
    const auto source = temporary("wiola-prepared-source.bin"),
               output = temporary("wiola-prepared-output.bin");
    Cleanup cleanup{
        {source, output}
    };

    std::ofstream{source} << "source";
    std::ofstream{output} << "output";

    ChunkProvider provider;
    provider.source = source;

    const auto validation = wiola::app::prepare_media_replacement(source, output, provider);

    ASSERT_TRUE(validation.prepared);

    std::ofstream{source, std::ios::app} << "external metadata";

    const auto external = bytes(source);
    auto replacement = wiola::media::native_file_replacement(wiola::media::fingerprint_media);
    const auto result =
        wiola::app::commit_prepared_media_replacement(*validation.prepared, *replacement);

    EXPECT_EQ(result.error, wiola::media::MetadataWriteError::conflicted);
    EXPECT_EQ(bytes(source), external);
}

class RefusingReplacement final : public wiola::media::FileReplacement {
public:
    wiola::media::FileReplacementResult replace(wiola::media::FileReplacementRequest request,
        const std::function<bool()>& guard) override
    {
        captured = std::move(request);
        EXPECT_TRUE(guard());

        return {.error = wiola::media::FileReplacementError::io, .detail = "driver refused"};
    }

    wiola::media::FileReplacementResult recover(const std::filesystem::path&) override
    {
        ADD_FAILURE() << "replacement policy must not choose a recovery mechanism";
        return {};
    }

    std::optional<wiola::media::FileReplacementRequest> captured;
};

TEST(MediaReplacement, SuppliesValidatedOwnedInputsToTheSelectedDriverWithoutNativeFallback)
{
    const auto source = temporary("wiola-driver-source.bin");
    const auto output = temporary("wiola-driver-output.bin");
    Cleanup cleanup{
        {source, output}
    };

    std::ofstream{source} << "source";
    std::ofstream{output} << "output";

    ChunkProvider provider;
    provider.source = source;

    const auto validation = wiola::app::prepare_media_replacement(source, output, provider);

    ASSERT_TRUE(validation.prepared);

    const auto original = bytes(source);
    RefusingReplacement driver;

    const auto outcome = wiola::app::commit_prepared_media_replacement(*validation.prepared, driver,
        {}, {.before_commit = {}, .backup_suffix = "operation"});

    ASSERT_TRUE(driver.captured);
    EXPECT_EQ(driver.captured->source, source);
    EXPECT_EQ(driver.captured->output, output);
    EXPECT_EQ(driver.captured->backup, source.string() + ".wiola-backup.operation");
    EXPECT_EQ(driver.captured->original_digest, validation.prepared->source_fingerprint);
    EXPECT_EQ(driver.captured->output_digest, validation.prepared->output_fingerprint);
    EXPECT_EQ(outcome.error, wiola::media::MetadataWriteError::io);
    EXPECT_FALSE(outcome.source_modified);
    EXPECT_EQ(outcome.detail, "driver refused");
    EXPECT_EQ(bytes(source), original);
    EXPECT_TRUE(std::filesystem::exists(output));
}

TEST(MediaReplacement, AdmissionAndCancelledCommitPreserveTheSource)
{
    using namespace wiola;
    wiola::testing::TemporaryDirectory directory;
    const auto source = directory.path() / "source.wav";
    const auto output = directory.path() / "output.wav";
    std::ofstream{source} << "source";
    std::ofstream{output} << "output";
    auto unavailable = wiola::testing::FakeMediaProvider::unavailable();
    EXPECT_EQ(app::prepare_media_replacement(source, source, *unavailable).failure.error,
        media::MetadataWriteError::invalid_edit);
    EXPECT_EQ(app::prepare_media_replacement(directory.path() / "missing", output, *unavailable)
                  .failure.error,
        media::MetadataWriteError::io);
    EXPECT_EQ(app::prepare_media_replacement(source, output, *unavailable).failure.error,
        media::MetadataWriteError::invalid_output);

    auto replacement = media::native_file_replacement(media::fingerprint_media);
    std::stop_source cancelled;
    cancelled.request_stop();
    const app::PreparedMediaReplacement prepared{source, output, *media::fingerprint_media(source),
        "staged"};
    EXPECT_EQ(app::commit_prepared_media_replacement(prepared, *replacement,
                  {.stop = cancelled.get_token()})
                  .error,
        media::MetadataWriteError::cancelled);
    EXPECT_TRUE(std::filesystem::exists(source));
}

TEST(MediaReplacement, MismatchedDecoderFormatsAndLengthsRejectStagedOutput)
{
    using namespace wiola;
    for (const bool different_format : {false, true}) {
        wiola::testing::TemporaryDirectory directory;
        const auto source = directory.path() / "source.wav";
        const auto output = directory.path() / "output.wav";
        std::ofstream{source} << "source";
        std::ofstream{output} << "output";
        auto provider = wiola::testing::FakeMediaProvider::decoder_only(
            [&](const auto& resource, const auto&) -> media::DecoderOpenResult {
                const auto local = media::local_path(resource);
                const bool staged = local && *local == output;
                pcm::StreamSpec spec;
                if (different_format && staged)
                    spec.sample_rate = units::Frequency{22050};
                const auto length = pcm::Frames{staged ? 20U : 10U};
                return std::unique_ptr<media::AudioDecoder>{
                    std::make_unique<wiola::testing::FakeDecoder>(length, spec)};
            }
        );
        const auto result = app::prepare_media_replacement(source, output, *provider);
        EXPECT_FALSE(result.prepared);
        EXPECT_EQ(result.failure.error, media::MetadataWriteError::invalid_output);
        EXPECT_NE(result.failure.detail.find(different_format ? "format" : "different frame"),
            std::string::npos);
        EXPECT_FALSE(std::filesystem::exists(output));
        EXPECT_TRUE(std::filesystem::exists(source));
    }
}

} // namespace
