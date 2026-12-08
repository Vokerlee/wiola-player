/**
 * @file
 * @brief Desktop discovery ownership for optional localhost control.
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

#include "local_control_host.hpp"

#if WIOLA_HAS_REMOTE_CONTROL
#include <wiola/qt/paths.hpp>

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QSaveFile>
#include <remote/endpoint.hpp>
#endif

#include <stdexcept>
#include <utility>

namespace wiola::app {

#if WIOLA_HAS_REMOTE_CONTROL
struct LocalControlHost::Impl {
    Impl(PlayerControl::Handle player, LocalControlOptions options)
        : path{platform::qt::QtPathAdapter::to_qt(options.descriptor)}
        , lock{path + ".lock"}
    {
        if (path.isEmpty() || !QDir{}.mkpath(QFileInfo{path}.absolutePath()))
            throw std::runtime_error{"Cannot create local control discovery directory"};
        if (!lock.tryLock(0))
            throw std::runtime_error{"Local control discovery file already in use"};

        remote::EndpointOptions settings;
        settings.transport.port = options.port;
        settings.transport.allowed_origins = std::move(options.allowed_origins);
        endpoint = std::make_unique<remote::PlayerEndpoint>(std::move(player), std::move(settings));
        const auto info = endpoint->info();
        const QJsonObject value{
            {"version", static_cast<qint64>(info.version) },
            {"url",     QString::fromStdString(info.url)  },
            {"token",   QString::fromStdString(info.token)}
        };
        contents = QJsonDocument{value}.toJson(QJsonDocument::Compact);

        QSaveFile file{path};
        file.setDirectWriteFallback(false);
        if (!file.open(QIODevice::WriteOnly) ||
            !file.setPermissions(QFile::ReadOwner | QFile::WriteOwner) ||
            file.write(contents) != contents.size() || !file.commit())
            throw std::runtime_error{"Cannot publish local control discovery file"};
    }

    ~Impl() { close(); }

    void close()
    {
        if (std::exchange(closed, true))
            return;
        endpoint->stop();
        // Keep a file that someone replaced manually, even while our lock was held.
        QFile file{path};
        if (file.open(QIODevice::ReadOnly) && file.readAll() == contents) {
            file.close();
            QFile::remove(path);
        }
        lock.unlock();
    }

    QString path;
    QLockFile lock;
    QByteArray contents;
    std::unique_ptr<remote::PlayerEndpoint> endpoint;
    bool closed{};
};
#else
struct LocalControlHost::Impl { };
#endif

LocalControlHost::LocalControlHost(PlayerControl::Handle player, LocalControlOptions options)
{
#if WIOLA_HAS_REMOTE_CONTROL
    impl_ = std::make_shared<Impl>(std::move(player), std::move(options));
#else
    static_cast<void>(player);
    static_cast<void>(options);
    throw std::runtime_error{"This build excludes local control"};
#endif
}

LocalControlHost::~LocalControlHost()
{
    stop();
}

void LocalControlHost::poll()
{
#if WIOLA_HAS_REMOTE_CONTROL
    const auto state = impl_;
    if (!state || state->closed)
        return;
    try {
        if (!state->endpoint->poll())
            state->close();
    } catch (const std::exception& error) {
        qWarning() << "Local control stopped:" << error.what();
        state->close();
    }
#endif
}

void LocalControlHost::stop()
{
#if WIOLA_HAS_REMOTE_CONTROL
    if (impl_)
        impl_->close();
#endif
}

} // namespace wiola::app
