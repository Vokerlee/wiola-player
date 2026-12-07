/**
 * @file
 * @brief Native measurements of playlist summary and idle observation costs.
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

#include <fakes/decoder.hpp>
#include <fakes/output.hpp>
#include <fakes/provider.hpp>
#include <wiola/app/control/player_control.hpp>
#include <wiola/app/playback/volume_control.hpp>
#include <wiola/library/in_memory_repository.hpp>

#include <chrono>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace {

using namespace wiola;
using namespace wiola::app;

struct Store final : PlaybackSettingsWriter {
    void write_volume_position(int) override { }

    void write_boosted(bool) override { }

    void write_equalizer_program(const audio::EqualizerProgram&) override { }

    void write_equalizer_settings(const audio::EqualizerSettings&) override { }
};

template<typename Action>
void measure(const char* name, std::size_t iterations, Action action)
{
    for (int trial = 0; trial < 3; ++trial) {
        std::size_t checksum{};
        const auto start = std::chrono::steady_clock::now();
        for (std::size_t iteration = 0; iteration < iterations; ++iteration)
            checksum += action();
        const auto elapsed =
            std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start)
                .count();
        std::cout << "{\"benchmark\":\"" << name << "\",\"trial\":" << trial
                  << ",\"iterations\":" << iterations << ",\"mean_us\":" << elapsed / iterations
                  << ",\"checksum\":" << checksum << "}\n";
    }
}

} // namespace

int main()
{
    constexpr std::size_t playlists = 100;
    constexpr std::size_t entries_per_playlist = 1000;
    constexpr std::size_t label_bytes = 8192;
    library::InMemoryRepository repository;
    library::RepositoryTransaction seed{repository, [](const auto&) { return true; }};
    library::TrackRecord track;
    track.id = {"track"};
    if (!repository.put_track(track))
        throw std::runtime_error{"track seed rejected"};
    for (std::size_t index = 0; index < playlists; ++index) {
        library::PlaylistRecord record;
        record.id = {"playlist-" + std::to_string(index)};
        record.name = std::string(64, 'p');
        record.entries.reserve(entries_per_playlist);
        for (std::size_t entry = 0; entry < entries_per_playlist; ++entry)
            record.entries.push_back({{"entry-" + std::to_string(entry)}, track.id});
        if (!repository.put_playlist(std::move(record)))
            throw std::runtime_error{"playlist seed rejected"};
    }
    if (!seed.commit())
        throw std::runtime_error{"catalog seed rejected"};
    SearchIndex index;
    CatalogControl catalog{repository, index};
    PlaybackService playback{testing::passive_output,
        testing::FakeMediaProvider::decoder_only([](const auto&, const auto&) {
            return media::DecoderOpenResult{std::make_unique<testing::FakeDecoder>()};
        })};
    Store store;
    VolumeControl volume{playback, store};
    PlayerControl control{playback, volume};
    static_cast<void>(control.open_resources({
        {"test", "track", std::string(label_bytes, 't')}
    }));
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{5};
    while (playback.reading() && std::chrono::steady_clock::now() < deadline)
        std::this_thread::yield();
    static_cast<void>(playback.pump());
    if (!playback.loaded())
        throw std::runtime_error{"passive fixture did not load"};
    control.synchronize();

    std::cout << "{\"benchmark\":\"control_context\",\"playlists\":" << playlists
              << ",\"entries_per_playlist\":" << entries_per_playlist << ",\"entry_storage_bytes\":"
              << playlists * entries_per_playlist * sizeof(library::PlaylistEntryRecord)
              << ",\"resource_label_bytes\":" << label_bytes
              << ",\"hardware_threads\":" << std::thread::hardware_concurrency() << "}\n";
    measure("playlist_summaries", 50,
        [&] { return std::get<PlaylistPage>(catalog.playlists(32)).playlists.size(); });
    measure("idle_control", 10000, [&] {
        control.synchronize();
        return std::size_t{};
    });
}
