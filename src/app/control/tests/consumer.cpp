/**
 * @file
 * @brief Ordinary standard C++ consumer of the player control contract.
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

#include <array>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <thread>

#if defined(QT_CORE_LIB) || defined(QT_GUI_LIB) || defined(QT_WIDGETS_LIB)
#error The player control consumer must not depend on Qt.
#endif

namespace {

using namespace wiola;
using namespace wiola::app;

void require(bool accepted, const char* message)
{
    if (!accepted)
        throw std::runtime_error{message};
}

ControlEffect applied(ControlResult result)
{
    require(std::holds_alternative<ControlEffect>(result), "native command rejected");
    return std::get<ControlEffect>(std::move(result));
}

struct Store final : PlaybackSettingsWriter,
                     EqualizerPresetStore {
    int volume{100};
    std::vector<EqualizerPreset> presets;

    void write_volume_position(int value) override { volume = value; }

    void write_boosted(bool) override { }

    void write_equalizer_program(const audio::EqualizerProgram&) override { }

    void write_equalizer_settings(const audio::EqualizerSettings&) override { }

    std::vector<EqualizerPreset> read_presets(float) const override { return presets; }

    bool write_presets(const std::vector<EqualizerPreset>& values) override
    {
        presets = values;
        return true;
    }
};

void settle(PlaybackService& playback, PlayerControl& control)
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{5};
    while (playback.reading() && std::chrono::steady_clock::now() < deadline)
        std::this_thread::yield();
    require(!playback.reading(), "supplied decoder did not finish");
    static_cast<void>(playback.pump());
    control.synchronize();
    require(playback.loaded(), "supplied decoder was not installed");
}

void consume()
{
    PlaybackService playback{testing::passive_output,
        testing::FakeMediaProvider::decoder_only([](const auto&, const auto&) {
            return media::DecoderOpenResult{
                std::make_unique<testing::FakeDecoder>(pcm::Frames{48000})};
        })};
    Store store;
    VolumeControl volume{playback, store};
    EqualizerPresets presets{store, playback.equalizer_config().max_band_gain_db};
    EqualizerControl equalizer{playback, store, &presets};
    library::InMemoryRepository repository;
    SearchIndex index;
    library::RepositoryTransaction seed{repository, [](const auto&) { return true; }};
    for (const auto* key : {"first", "second"}) {
        library::TrackRecord track;
        track.id = {key};
        track.locations = {std::string{"resource:"} + key};
        track.embedded.title = key;
        require(repository.put_track(track), "track seed rejected");
        require(index.upsert(track), "index seed rejected");
    }
    const auto playlist = repository.create_playlist("Consumer playlist");
    const auto first_entry = repository.append_track(playlist, library::MediaId{"first"});
    require(first_entry.has_value(), "playlist seed rejected");
    require(repository.append_track(playlist, library::MediaId{"second"}).has_value(),
        "second entry rejected");
    require(static_cast<bool>(seed.commit()), "seed transaction rejected");
    CatalogControl catalog{repository, index,
        [](const auto& track) -> std::optional<media::ResourceReference> {
            return media::ResourceReference{"test", track.id.value, track.display_title()};
        },
        [](const auto&) { return true; }};

    std::size_t queue_saves{};
    PlayerControl::Handle retired;
    {
        PlayerControl control{playback, volume, QueueControl::Persist{[&] {
                                  ++queue_saves;
                                  return ControlDurability::saved;
                              }}};
        control.bind_catalog(catalog.handle());
        control.bind_equalizer(equalizer.handle());
        retired = control.handle();
        const auto client = control.handle();
        std::size_t observations{};
        auto subscription =
            client.get()->observe([&](const ControlObservation&) { ++observations; });

        library::SearchQuery query;
        query.title = "first";
        const auto search = std::get<SearchPage>(client.get()->search(query));
        require(search.tracks.size() == 1, "catalog search mismatch");
        require(std::get<PlaylistPage>(client.get()->playlists()).playlists.size() == 1,
            "playlist listing mismatch");
        require(std::get<PlaylistEntriesPage>(client.get()->entries(playlist)).entries.size() == 2,
            "entry listing mismatch");
        require(applied(client.get()->open_playlist(playlist, first_entry)).operation.has_value(),
            "missing open receipt");
        settle(playback, control);
        const auto opened = client.get()->state();
        require(opened.playback.identity.has_value(), "missing installed identity");
        applied(client.get()->set_playback(PlaybackIntent::playing));
        applied(client.get()->set_playback(PlaybackIntent::paused));
        applied(client.get()->set_playback(PlaybackIntent::playing));
        applied(client.get()->seek({*opened.playback.identity, units::Time{.01}}));
        applied(client.get()->set_volume(65));
        require(store.volume == 65, "volume store mismatch");
        applied(client.get()->set_repeat(engine::RepeatMode::all));
        applied(client.get()->set_shuffled(true));
        applied(client.get()->set_shuffled(false));
        applied(client.get()->skip(TrackDirection::next));
        applied(client.get()->skip(TrackDirection::previous));
        settle(playback, control);
        applied(client.get()->set_playback(PlaybackIntent::stopped));

        const std::array media{library::MediaId{"first"}};
        applied(client.get()->open_media(media));
        settle(playback, control);
        applied(client.get()->append_media(media));
        const media::ResourceReference resource{"test", "external", "External"};
        applied(client.get()->append_resources({resource}));
        const auto queue = std::get<QueuePage>(client.get()->queue());
        require(queue.tracks.size() == 3, "append changed the wrong queue");
        applied(client.get()->play_queue(queue.tracks.back().id));
        settle(playback, control);
        const std::array removed{queue.tracks[1].id};
        applied(client.get()->remove_queue(removed));
        require(applied(
                    client.get()->append_playlist(playlist,
                        {
                            {{"first"}, {}}
        })
                ).accepted_count == 1,
            "saved append mismatch");
        const std::array entries{*first_entry};
        applied(client.get()->remove_playlist_entries(playlist, entries));

        require(!std::get<PresetCatalog>(client.get()->preset_catalog()).presets.empty(),
            "empty preset catalog");
        applied(client.get()->apply_preset({"builtin:rock"}));
        const auto mode = equalizer.mode();
        const auto& comparison = equalizer.workspace().modes[static_cast<std::size_t>(mode)];
        require(presets.save({.name = "Saved", .program = comparison.versions[comparison.active]}),
            "preset save mismatch");
        const auto id = presets.values().back().id;
        applied(client.get()->apply_preset({"builtin:flat"}));
        applied(client.get()->apply_preset(id));
        require(std::get<PresetState>(client.get()->preset_state()).matched == id,
            "saved preset identity mismatch");
        applied(client.get()->set_equalizer_enabled(false));
        require(!client.get()->state().equalizer->enabled, "bypass mismatch");
        require(EqualizerPresets{store, 12}.values().back().id == id,
            "preset identity did not survive restart");

        applied(client.get()->open_resources({resource}));
        settle(playback, control);
        require(!client.get()->completions().values.empty(), "missing completion history");
        applied(client.get()->clear_queue());
        playback.stop_accepting();
        control.synchronize();
        require(!client.get()->state().accepting, "shutdown admission remained open");
        require(std::get<ControlError>(client.get()->set_volume(20)) == ControlError::shutting_down,
            "shutdown command accepted");
        require(observations != 0 && queue_saves != 0, "host collaborators were not used");
        require(search.tracks.front().title == "first", "owned search result changed");
    }
    require(retired.get() == nullptr, "retired client retained the facade");
}

} // namespace

int main()
{
    try {
        consume();
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
