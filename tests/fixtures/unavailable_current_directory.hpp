/**
 * @file
 * @brief Scoped POSIX current-directory failure for native boundary tests.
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

#include "temporary_directory.hpp"

#include <filesystem>
#include <system_error>

namespace wiola::testing {

#ifndef _WIN32
/// POSIX permits unlinking the current directory. Each test runner owns its process directory.
/// Restores the original directory before removing the temporary parent.
class UnavailableCurrentDirectory final {
public:
    UnavailableCurrentDirectory()
        : previous_{std::filesystem::current_path()}
    {
        const auto abandoned = directory_.path() / "abandoned";
        std::filesystem::create_directory(abandoned);
        std::filesystem::current_path(abandoned);
        std::error_code error;
        std::filesystem::remove(abandoned, error);

        if (error) {
            std::filesystem::current_path(previous_);
            throw std::system_error{error};
        }
    }

    ~UnavailableCurrentDirectory()
    {
        std::error_code ignored;
        std::filesystem::current_path(previous_, ignored);
    }

    UnavailableCurrentDirectory(const UnavailableCurrentDirectory&) = delete;
    UnavailableCurrentDirectory& operator=(const UnavailableCurrentDirectory&) = delete;

private:
    TemporaryDirectory directory_;
    std::filesystem::path previous_;
};
#endif

} // namespace wiola::testing
