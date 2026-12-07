/**
 * @file
 * @brief Portable control state, structural ownership and client observation.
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

#include <fakes/decoder.hpp>
#include <fakes/output.hpp>
#include <fakes/provider.hpp>
#include <wiola/app/control/player_control.hpp>
#include <wiola/app/playback/playback_service.hpp>
#include <wiola/app/playback/volume_control.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <stdexcept>
#include <thread>

namespace wiola::app::test {

struct Settings final : app::PlaybackSettingsWriter {
    std::size_t writes{};
    int stored_volume{100};
    bool fail{false};

    void writing()
    {
        if (fail)
            throw std::runtime_error{"store unavailable"};
        ++writes;
    }

    void write_volume_position(int value) override
    {
        writing();
        stored_volume = value;
    }

    void write_boosted(bool) override { writing(); }

    void write_equalizer_program(const audio::EqualizerProgram&) override { writing(); }

    void write_equalizer_settings(const audio::EqualizerSettings&) override { writing(); }
};

class PlayerControlTest : public ::testing::Test {
protected:
    app::PlaybackService playback{wiola::testing::passive_output,
        wiola::testing::FakeMediaProvider::decoder_only([](const auto&, const auto&) {
            return media::DecoderOpenResult{std::make_unique<wiola::testing::FakeDecoder>()};
        })};
    Settings settings;
    app::VolumeControl volume{playback, settings};
};

inline bool complete_load(app::PlaybackService& playback)
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{5};
    while (playback.reading() && std::chrono::steady_clock::now() < deadline)
        std::this_thread::yield();
    if (playback.reading())
        return false;

    static_cast<void>(playback.pump());
    return playback.loaded();
}

inline bool load(app::PlaybackService& playback)
{
    static_cast<void>(playback.open({
        media::ResourceReference{"test", "track", "Track"}
    }));
    return complete_load(playback);
}

} // namespace wiola::app::test
