/**
 * @file
 * @brief Native measurements of cold artwork and interactive equalizer rendering.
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

#include <fakes/output.hpp>
#include <fakes/player_control.hpp>
#include <fakes/provider.hpp>
#include <qt/widgets/appearance/artwork_presentation.hpp>
#include <qt/widgets/appearance/theme.hpp>
#include <qt/widgets/controls/equalizer/panel.hpp>
#include <qt/widgets/controls/equalizer/response_graph.hpp>
#include <wiola/app/playback/equalizer_control.hpp>
#include <wiola/qt/storage/settings.hpp>

#include <QApplication>
#include <QBuffer>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QImage>
#include <QSettings>
#include <QTemporaryDir>

#include <array>
#include <cmath>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>

namespace {

using namespace wiola;

std::shared_ptr<media::Artwork> encode_fixture_image(const char* format, int size)
{
    QImage pixels{size, size, QImage::Format_RGB32};
    for (int y = 0; y < size; ++y) {
        auto* line = reinterpret_cast<QRgb*>(pixels.scanLine(y));
        for (int x = 0; x < size; ++x)
            line[x] = qRgb((13 * x + 7 * y) % 256, (x / 16 + y / 16) % 256, (x ^ y) % 256);
    }

    QByteArray bytes;
    QBuffer buffer{&bytes};
    buffer.open(QIODevice::WriteOnly);
    if (!pixels.save(&buffer, format, 85))
        throw std::runtime_error{"Cannot encode fixture"};

    auto artwork = std::make_shared<media::Artwork>();
    artwork->data.assign(reinterpret_cast<const std::byte*>(bytes.data()),
        reinterpret_cast<const std::byte*>(bytes.data() + bytes.size()));
    artwork->content_id = media::artwork_content_id(*artwork);
    return artwork;
}

void measure_artwork()
{
    QElapsedTimer clock;
    QWidget styled;

    for (const auto* format : {"JPEG", "PNG"}) {
        const auto image = encode_fixture_image(format, 3072);

        for (int trial = 0; trial < 5; ++trial) {
            gui::ArtworkPresentationService presentation;
            clock.start();
            const auto pixmap = presentation.cover(styled, library::MediaId{"image"}, image,
                {.cover_size = 96, .dpr = 1});
            const auto cold_ms = clock.nsecsElapsed() / 1e6;

            std::cout << "{\"task\":\"artwork-cold\",\"format\":\"" << format
                      << "\",\"trial\":" << trial << ",\"ms\":" << cold_ms
                      << ",\"cached_bytes\":" << presentation.statistics().decoded_bytes
                      << ",\"width\":" << pixmap.width() << "}" << std::endl;

            clock.start();
            for (int repeat = 0; repeat < 1000; ++repeat)
                static_cast<void>(presentation.cover(styled, library::MediaId{"image"}, image,
                    {.cover_size = 96, .dpr = 1}));
            const auto warm_ms = clock.nsecsElapsed() / 1e6;

            std::cout << "{\"task\":\"artwork-warm-1000\",\"format\":\"" << format
                      << "\",\"ms\":" << warm_ms << "}" << std::endl;
        }

        for (int trial = 0; trial < 3; ++trial) {
            gui::ArtworkPresentationService album;
            clock.start();
            for (int track = 0; track < 20; ++track)
                static_cast<void>(album.cover(styled,
                    library::MediaId{"track-" + std::to_string(track)}, image,
                    {.cover_size = 96, .dpr = 1}));
            const auto album_ms = clock.nsecsElapsed() / 1e6;

            std::cout << "{\"task\":\"artwork-album-20\",\"format\":\"" << format
                      << "\",\"ms\":" << album_ms << ",\"decodes\":" << album.statistics().decodes
                      << ",\"decoded_bytes\":" << album.statistics().decoded_bytes
                      << ",\"pixmap_bytes\":" << album.statistics().pixmap_bytes << "}"
                      << std::endl;
        }
    }
}

void measure_equalizer()
{
    QElapsedTimer clock;
    QTemporaryDir directory;
    if (!directory.isValid())
        throw std::runtime_error{"Cannot create isolated benchmark settings"};
    QSettings settings{directory.filePath("eq.ini"), QSettings::IniFormat};
    platform::qt::QtSettingsAdapter writer{settings};
    app::PlaybackService playback{testing::passive_output,
        testing::FakeMediaProvider::unavailable()};
    app::EqualizerControl control{playback, writer};

    for (const int count : {10, 15, 32, 64}) {
        audio::BandLayout layout{.first = units::Frequency{31.25},
            .count = static_cast<std::size_t>(count),
            .ratio = std::pow(512., 1. / (count - 1)),
            .quality = 2.15};
        if (!control.apply_program(audio::EqualizerProgram::graphic(layout)))
            throw std::runtime_error{"Cannot apply EQ fixture"};

        wiola::testing::PlayerControls commands{playback, writer, control};
        gui::EqualizerPanel panel{control, commands.player.handle(), nullptr};
        panel.resize(1100, 850);
        panel.show();
        panel.findChild<QCheckBox*>("equalizerSpectrumEnabled")->setChecked(false);
        QCoreApplication::processEvents();
        auto* gain = panel.findChild<QDoubleSpinBox*>("equalizerBandGain");

        for (const bool grouped : {false, true}) {
            if (grouped)
                control.begin_edit();

            for (int edit = 0; edit < 20; ++edit) {
                clock.start();
                gain->setValue(edit % 2 ? 1. : .5);
                const auto command_ms = clock.nsecsElapsed() / 1e6;
                QCoreApplication::processEvents();
                const auto frame_ms = clock.nsecsElapsed() / 1e6;

                std::cout << "{\"task\":\"eq-edit\",\"bands\":" << count
                          << ",\"grouped\":" << grouped << ",\"command_ms\":" << command_ms
                          << ",\"ms\":" << frame_ms << "}" << std::endl;
            }

            if (grouped)
                control.finish_edit();
        }

        panel.close();
    }
}

void measure_spectrum_frames()
{
    gui::EqualizerGraph graph;
    graph.resize(900, 480);
    const audio::BandLayout layout{.first = units::Frequency{25},
        .count = 15,
        .ratio = std::cbrt(4.0)};
    const auto program = audio::EqualizerProgram::graphic(layout);
    std::array<bool, audio::EqualizerProgram::capacity> active;
    active.fill(true);
    graph.set_program(program, active, 12);
    graph.select_band(program.bands[0].id);

    auto before = std::make_shared<audio::Spectrum>();
    before->spec.sample_rate = units::Frequency{48000};
    for (int index = 0; index <= 2048; ++index) {
        const auto frequency = 24000.0 * index / 2048;
        before->bins.push_back({units::Frequency{frequency},
            std::exp(-frequency / 6000) * (.1 + .03 * std::sin(index))});
    }
    auto after = std::make_shared<audio::Spectrum>(*before);
    for (auto& bin : after->bins)
        bin.power *= .8;
    graph.set_spectrum(before, after);
    graph.show();
    QCoreApplication::processEvents();

    QElapsedTimer clock;
    for (int frame = 0; frame < 20; ++frame) {
        clock.start();
        const auto image = graph.grab();
        const auto frame_ms = clock.nsecsElapsed() / 1e6;
        std::cout << "{\"task\":\"spectrum-frame\",\"bins\":2049,\"ms\":" << frame_ms
                  << ",\"width\":" << image.width() << "}" << std::endl;
    }
}

} // namespace

int main(int argc, char** argv)
{
#ifndef _WIN32
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
#endif
    QApplication application{argc, argv};
    wiola::gui::apply_theme(wiola::gui::Theme::dark);
    measure_artwork();
    measure_equalizer();
    measure_spectrum_frames();
}
