/**
 * @file
 * @brief M3U8 import/export regression tests.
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

#include <app/library/local_identity.hpp>
#include <fakes/repository.hpp>
#include <qt/application/library/m3u_playlist.hpp>
#include <wiola/library/in_memory_repository.hpp>
#include <wiola/qt/paths.hpp>

#include <QCoreApplication>
#include <QTemporaryDir>
#include <gtest/gtest.h>

namespace {

class M3uPlaylist : public testing::Test {
protected:
    std::filesystem::path path(const char* name) const
    {
        return wiola::platform::qt::QtPathAdapter::from_qt(directory.filePath(name));
    }

    QTemporaryDir directory;
};

TEST_F(M3uPlaylist, RoundTripsUtf8RelativePathsAndDuplicateOccurrences)
{
    wiola::library::InMemoryRepository original;
    wiola::library::TrackRecord first;
    first.id = wiola::app::media_id_for(path("music/first.flac"));
    first.embedded.title = "First";
    first.embedded.artist = "Artist";
    first.embedded.duration = wiola::units::Time{12.5};
    first.locations = {path("music/first.flac")};

    wiola::library::TrackRecord second;
    second.id = wiola::app::media_id_for(path("music/é.flac"));
    second.locations = {path("music/é.flac")};
    ASSERT_TRUE(original.put_track(first));
    ASSERT_TRUE(original.put_track(second));

    const auto playlist = original.create_playlist("Favorites");

    ASSERT_TRUE(original.append_track(playlist, first.id));
    ASSERT_TRUE(original.append_track(playlist, second.id));
    ASSERT_TRUE(original.append_track(playlist, first.id));

    QByteArray encoded;

    ASSERT_EQ(wiola::app::M3uPlaylist::export_playlist(original, playlist, path(""), encoded),
        wiola::app::M3uError::none);
    EXPECT_TRUE(encoded.startsWith("#EXTM3U\n"));
    EXPECT_TRUE(encoded.contains("#EXTINF:12.500,Artist - First\n"));
    EXPECT_TRUE(encoded.contains("music/first.flac"));
    EXPECT_FALSE(encoded.contains(wiola::platform::qt::QtPathAdapter::to_qt(path("")).toUtf8()));

    wiola::library::InMemoryRepository imported;
    wiola::library::PlaylistId restored;

    ASSERT_EQ(wiola::app::M3uPlaylist::import_playlist(
                  imported, [](const auto&) { return true; }, path(""), "Imported", encoded,
                  restored
              ),
        wiola::app::M3uError::none);

    const auto* saved = imported.playlist(restored);

    ASSERT_NE(saved, nullptr);
    ASSERT_EQ(saved->entries.size(), 3);
    EXPECT_EQ(saved->entries[0].media, first.id);
    EXPECT_EQ(saved->entries[1].media, second.id);
    EXPECT_EQ(saved->entries[2].media, first.id);
    EXPECT_EQ(imported.track(first.id)->embedded.artist, "Artist");
    EXPECT_TRUE(imported.track(first.id)->missing);
}

TEST_F(M3uPlaylist, AcceptsCrlfCommentsAndRetainsMissingEntries)
{
    wiola::library::InMemoryRepository repository;
    wiola::library::PlaylistId imported;

    ASSERT_EQ(wiola::app::M3uPlaylist::import_playlist(
                  repository, [](const auto&) { return true; }, path(""), "Missing",
                  "#EXTM3U\r\n# comment\r\n\r\nmissing.wav\r\n", imported
              ),
        wiola::app::M3uError::none);

    const auto* saved = repository.playlist(imported);

    ASSERT_NE(saved, nullptr);
    ASSERT_EQ(saved->entries.size(), 1);

    const auto* track = repository.track(saved->entries.front().media);

    ASSERT_NE(track, nullptr);
    EXPECT_TRUE(track->missing);
    EXPECT_EQ(track->locations.front(), path("missing.wav"));
}

TEST_F(M3uPlaylist, RejectsInvalidUtf8AndMalformedExtinfWithoutPartialChanges)
{
    wiola::library::InMemoryRepository repository;
    wiola::library::PlaylistId imported;

    EXPECT_EQ(wiola::app::M3uPlaylist::import_playlist(
                  repository, [](const auto&) { return true; }, path(""), "Invalid",
                  QByteArray{"\xC3\x28", 2}, imported
              ),
        wiola::app::M3uError::malformed);
    EXPECT_EQ(wiola::app::M3uPlaylist::import_playlist(
                  repository, [](const auto&) { return true; }, path(""), "Invalid",
                  "#EXTINF:not-a-duration,Title\nfile.wav\n", imported
              ),
        wiola::app::M3uError::malformed);
    EXPECT_TRUE(repository.playlists().empty());
    EXPECT_TRUE(repository.tracks().empty());
}

TEST_F(M3uPlaylist, BoundsInputBeforeParsing)
{
    wiola::library::InMemoryRepository repository;
    wiola::library::PlaylistId imported;
    const QByteArray oversized(16 * 1024 * 1024 + 1, 'x');

    EXPECT_EQ(wiola::app::M3uPlaylist::import_playlist(
                  repository, [](const auto&) { return true; }, path(""), "Large", oversized,
                  imported
              ),
        wiola::app::M3uError::too_large);
    EXPECT_TRUE(repository.playlists().empty());
}

TEST_F(M3uPlaylist, InvalidExportFactsAndImportNamesPreserveCallerState)
{
    using namespace wiola;
    library::InMemoryRepository repository;
    QByteArray output{"Keep previous export"};
    EXPECT_EQ(app::M3uPlaylist::export_playlist(repository, library::PlaylistId{"missing"},
                  path(""), output),
        app::M3uError::missing_playlist);
    library::TrackRecord track;
    track.id = library::MediaId{"media"};
    ASSERT_TRUE(repository.put_track(track));
    const auto playlist = repository.create_playlist("List");
    ASSERT_TRUE(repository.append_track(playlist, track.id));
    EXPECT_EQ(app::M3uPlaylist::export_playlist(repository, playlist, path(""), output),
        app::M3uError::invalid_record);
    track.locations = {"line\nbreak.wav"};
    ASSERT_TRUE(repository.put_track(track));
    EXPECT_EQ(app::M3uPlaylist::export_playlist(repository, playlist, path(""), output),
        app::M3uError::invalid_record);
    EXPECT_EQ(output, "Keep previous export");

    library::PlaylistId imported{"unchanged"};
    EXPECT_EQ(app::M3uPlaylist::import_playlist(
                  repository, [](const auto&) { return true; }, path(""), " ", "file.wav\n",
                  imported
              ),
        app::M3uError::invalid_record);
    EXPECT_EQ(app::M3uPlaylist::import_playlist(
                  repository, [](const auto&) { return true; }, path(""), "Invalid",
                  "#EXTINF:1\nfile.wav\n", imported
              ),
        app::M3uError::malformed);
    EXPECT_EQ(imported.value, "unchanged");
    EXPECT_EQ(repository.playlists().size(), 1);
}

TEST_F(M3uPlaylist, ExcessiveLinesCannotReplaceThePreviouslyAcceptedPlaylistId)
{
    wiola::library::InMemoryRepository repository;
    wiola::library::PlaylistId output{"previous"};
    int saves{};
    const auto persist = [&](const auto&) {
        ++saves;
        return true;
    };
    QByteArray lines(200002, '\n');
    EXPECT_EQ(wiola::app::M3uPlaylist::import_playlist(repository, persist, path(""),
                  "Too many lines", lines, output),
        wiola::app::M3uError::limit_exceeded);

    EXPECT_EQ(output.value, "previous");
    EXPECT_EQ(saves, 0);
    EXPECT_TRUE(repository.tracks().empty());
    EXPECT_TRUE(repository.playlists().empty());
}

TEST_F(M3uPlaylist, OversizedExportsKeepTheCallersPreviouslyAcceptedBytes)
{
    using namespace wiola;
    library::InMemoryRepository repository;
    library::TrackRecord track;
    track.id = {"media"};
    track.locations = {"track.wav"};
    track.embedded.title = std::string(32 * 1024, 'x');
    ASSERT_TRUE(repository.put_track(track));
    library::PlaylistRecord playlist;
    playlist.id = {"list"};
    playlist.name = "List";
    for (int i = 0; i < 1000; ++i)
        playlist.entries.push_back({{std::to_string(i)}, track.id});
    ASSERT_TRUE(repository.put_playlist(playlist));
    QByteArray output{"previous"};

    EXPECT_EQ(app::M3uPlaylist::export_playlist(repository, playlist.id, path(""), output),
        app::M3uError::too_large);
    EXPECT_EQ(output, "previous");

    playlist.entries.clear();
    for (int i = 0; i < 100001; ++i)
        playlist.entries.push_back({{std::to_string(i)}, track.id});
    ASSERT_TRUE(repository.put_playlist(playlist));
    EXPECT_EQ(app::M3uPlaylist::export_playlist(repository, playlist.id, path(""), output),
        app::M3uError::limit_exceeded);
    EXPECT_EQ(output, "previous");
}

} // namespace

int main(int argc, char** argv)
{
    testing::InitGoogleTest(&argc, argv);

    QCoreApplication application{argc, argv};

    return RUN_ALL_TESTS();
}

TEST(M3uRepositoryPort, IndependentCatalogRollsBackParsingAndPersistenceFailures)
{
    wiola::testing::ForwardingRepository repository;
    wiola::library::PlaylistId output{"unchanged"};
    const QByteArray valid{"#EXTM3U\n#EXTINF:1,Artist - Song\ntrack.mp3\n"};
    const auto reject = [](const auto&) {
        return false;
    };

    EXPECT_EQ(wiola::app::M3uPlaylist::import_playlist(repository, reject, std::filesystem::path{},
                  "Rejected", valid, output),
        wiola::app::M3uError::write_failed);
    EXPECT_TRUE(repository.tracks().empty());
    EXPECT_TRUE(repository.playlists().empty());
    EXPECT_EQ(output.value, "unchanged");
    EXPECT_EQ(repository.change_revision(), 0U);

    const QByteArray malformed{"#EXTM3U\ntrack.mp3\n#EXTINF:broken\nother.mp3\n"};
    EXPECT_EQ(wiola::app::M3uPlaylist::import_playlist(
                  repository, [](const auto&) { return true; }, std::filesystem::path{},
                  "Malformed", malformed, output
              ),
        wiola::app::M3uError::malformed);
    EXPECT_TRUE(repository.tracks().empty());
    EXPECT_TRUE(repository.playlists().empty());
    EXPECT_EQ(output.value, "unchanged");

    EXPECT_EQ(wiola::app::M3uPlaylist::import_playlist(
                  repository, [](const auto&) { return true; }, std::filesystem::path{}, "Imported",
                  valid, output
              ),
        wiola::app::M3uError::none);
    ASSERT_NE(repository.playlist(output), nullptr);
    EXPECT_EQ(repository.playlist(output)->entries.size(), 1U);
    EXPECT_EQ(repository.change_revision(), 1U);
}

TEST(M3uRepositoryPort, RejectedTrackAndOccurrenceWritesRollBackTheEntireImport)
{
    using namespace wiola;
    for (const auto rejected : {wiola::testing::ForwardingRepository::Write::track,
             wiola::testing::ForwardingRepository::Write::append_entry}) {
        wiola::testing::ForwardingRepository repository;
        repository.rejected_write = rejected;
        library::PlaylistId output{"previous"};
        int saves{};
        EXPECT_EQ(app::M3uPlaylist::import_playlist(
                      repository,
                      [&](const auto&) {
                          ++saves;
                          return true;
                      },
                      std::filesystem::path{}, "Import", "track.mp3\n", output
                  ),
            app::M3uError::invalid_record);
        EXPECT_EQ(output.value, "previous");
        EXPECT_TRUE(repository.tracks().empty());
        EXPECT_TRUE(repository.playlists().empty());
        EXPECT_EQ(saves, 0);
    }
}
