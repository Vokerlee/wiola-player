/**
 * @file
 * @brief Background metadata reading and merge regression tests.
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

#include <app/metadata/background_metadata.hpp>
#include <fakes/provider.hpp>
#include <wiola/app/metadata/metadata_merge.hpp>
#include <wiola/library/in_memory_repository.hpp>

#include <gtest/gtest.h>

#include <condition_variable>
#include <future>
#include <mutex>

namespace {

class FakeAsset final : public wiola::media::MediaAsset {
public:
    wiola::media::Result<wiola::media::MediaInfo>
    inspect(const wiola::media::OperationContext&) override
    {
        return wiola::media::unexpected{
            wiola::media::Error{wiola::media::ErrorCategory::unsupported, "test"}
        };
    }

    wiola::media::Result<wiola::media::Metadata>
    read_metadata(const wiola::media::OperationContext&) override
    {
        wiola::media::Metadata metadata;
        metadata.track.title = "Learned title";
        metadata.track.album = "Learned album";
        metadata.track.duration = wiola::units::Time{42};

        return metadata;
    }

    wiola::media::Result<std::unique_ptr<wiola::media::AudioDecoder>>
    create_decoder(const wiola::media::OperationContext&) override
    {
        return wiola::media::unexpected{
            wiola::media::Error{wiola::media::ErrorCategory::unsupported, "test"}
        };
    }
};

class FakeProvider final : public wiola::media::MediaProvider {
public:
    wiola::media::Result<std::unique_ptr<wiola::media::MediaAsset>>
    open(const wiola::media::ResourceReference&, const wiola::media::OperationContext&) override
    {
        return std::unique_ptr<wiola::media::MediaAsset>{std::make_unique<FakeAsset>()};
    }

    std::vector<std::string> playback_extensions() const override { return {".wav"}; }
};

TEST(MetadataMerge, ReadsAndMergesMetadataThroughTheBackgroundWorker)
{
    wiola::library::InMemoryRepository repository;
    wiola::library::TrackRecord record;
    record.id = wiola::library::MediaId{"media"};
    ASSERT_TRUE(repository.put_track(record));

    wiola::app::BackgroundMetadata reader{std::make_shared<FakeProvider>()};
    std::mutex mutex;
    std::condition_variable received;
    std::optional<wiola::app::BackgroundMetadataResult> result;

    ASSERT_TRUE(reader.enqueue(record.id, "track.wav",
        [&](wiola::app::BackgroundMetadataResult incoming) {
            std::lock_guard lock{mutex};

            result = std::move(incoming);
            received.notify_one();
        }));

    {
        std::unique_lock lock{mutex};
        ASSERT_TRUE(received.wait_for(lock, std::chrono::seconds{5},
            [&] { return result.has_value(); }));
    }

    ASSERT_TRUE(result.has_value());
    ASSERT_FALSE(result->error.has_value());
    ASSERT_TRUE(result->metadata.has_value());

    wiola::app::MetadataMerge merge;

    EXPECT_TRUE(merge.merge(repository, record.id, *result->metadata));
    EXPECT_EQ(repository.track(record.id)->embedded.title, "Learned title");
    EXPECT_EQ(repository.track(record.id)->embedded.album, "Learned album");
}

TEST(BackgroundMetadataLimits, OversizedEmbeddedArtworkIsDiscardedWithoutLosingTrackMetadata)
{
    auto provider = wiola::testing::FakeMediaProvider::metadata_only([](const auto&, const auto&) {
        wiola::media::Metadata metadata;
        metadata.track.title = "Retained title";
        metadata.artwork.data.resize(wiola::media::max_encoded_artwork_bytes + 1);
        metadata.artwork.mime_type = "image/png";
        return wiola::media::Result<wiola::media::Metadata>{std::move(metadata)};
    });
    wiola::app::BackgroundMetadata reader{provider};
    std::promise<wiola::app::BackgroundMetadataResult> delivered;
    auto future = delivered.get_future();
    ASSERT_TRUE(reader.enqueue(wiola::library::MediaId{"media"}, "track.wav",
        [&](auto result) { delivered.set_value(std::move(result)); }));
    ASSERT_EQ(future.wait_for(std::chrono::seconds{5}), std::future_status::ready);
    const auto result = future.get();
    ASSERT_TRUE(result.metadata);
    EXPECT_FALSE(result.error);
    EXPECT_EQ(result.metadata->track.title, "Retained title");
    EXPECT_TRUE(result.metadata->artwork.empty());
    EXPECT_TRUE(result.metadata->artwork.mime_type.empty());
    EXPECT_EQ(result.metadata->artwork.content_id, 0);
}

} // namespace
