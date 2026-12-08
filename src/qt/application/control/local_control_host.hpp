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

#pragma once

#include <wiola/app/control/player_control.hpp>

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace wiola::app {

struct LocalControlOptions {
    std::filesystem::path descriptor;
    std::uint16_t port{};
    std::vector<std::string> allowed_origins;
};

/// Desktop discovery-file ownership. The optional protocol/transport stay in src/remote.
class LocalControlHost final {
public:
    LocalControlHost(PlayerControl::Handle player, LocalControlOptions options);
    ~LocalControlHost();
    LocalControlHost(const LocalControlHost&) = delete;
    LocalControlHost& operator=(const LocalControlHost&) = delete;
    void poll();
    void stop();

private:
    struct Impl;
    std::shared_ptr<Impl> impl_;
};

} // namespace wiola::app
