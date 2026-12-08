/**
 * @file
 * @brief Program entry point.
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

#include "desktop_session.hpp"

#include <qt/application/player_application.hpp>
#include <wiola/audio/miniaudio/device.hpp>
#include <wiola/media/codecs/ffmpeg/composition.hpp>
#include <wiola/qt/paths.hpp>
#include <wiola/version.hpp>

#include <QApplication>
#include <QCommandLineParser>
#include <QSettings>

#include <iostream>
#include <memory>
#include <string_view>
#include <utility>

namespace {

wiola::app::PlayerRuntimeConfig desktop_runtime()
{
    wiola::app::PlayerRuntimeConfig config;
    config.provider = wiola::codec::ffmpeg::make_provider();
    config.output = [](wiola::audio::Source& source) {
        return std::make_unique<wiola::audio::Device>(source);
    };

    return config;
}

} // namespace

int main(int argc, char** argv)
{
    for (int i = 1; i < argc; ++i) {
        const std::string_view argument{argv[i]};

        if (argument == "-h" || argument == "--help") {
            std::cout << "Wiola media player\n"
                         "\n"
                         "Usage: wiola-player [OPTION]\n"
                         "\n"
                         "  -h, --help     Show this help and exit\n"
                         "  -v, --version  Show version and exit\n"
                         "  --control FILE Enable local control and publish its connection file\n"
                         "  --control-origin ORIGIN  Allow a browser origin (repeatable)\n";
            return 0;
        }

        if (argument == "-v" || argument == "--version") {
            std::cout << "wiola-player " << wiola::version << '\n';
            return 0;
        }
    }

    const QApplication app{argc, argv};

    QCommandLineParser parser;
    parser.addOption({"control", "Publish local control connection details", "file"});
    parser.addOption({"control-origin", "Allow an exact browser origin", "origin"});
    parser.process(app);

    auto config = desktop_runtime();
    if (parser.isSet("control")) {
        wiola::app::LocalControlOptions options;
        options.descriptor = wiola::platform::qt::QtPathAdapter::from_qt(parser.value("control"));
        for (const auto& origin : parser.values("control-origin"))
            options.allowed_origins.push_back(origin.toStdString());
        config.local_control = std::move(options);
    }

    QSettings settings{QSettings::IniFormat, QSettings::UserScope, "wiola-player", "settings"};
    return wiola::app::run_desktop_session(settings, std::move(config));
}
