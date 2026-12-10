/**
 * @file
 * @brief Bounded JSON-RPC envelopes for the local control adapter.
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

#include "completion_values.hpp"
#include "response_array.hpp"
#include "summary_text.hpp"

#include <array>
#include <cassert>
#include <utility>

namespace wiola::remote {
namespace {

static_assert(maximum_summary_text_bytes * 6 + 512 < ResponseArray::maximum_bytes);

boost::json::value error_value(const std::optional<engine::OperationError>& error)
{
    if (!error)
        return nullptr;

    const auto* media_error = std::get_if<media::Error>(&*error);
    const auto& detail =
        media_error ? media_error->detail : std::get<engine::OutputSetupError>(*error).detail;
    auto text = summary_text(detail);
    constexpr std::array codes{"unreadable", "not_mine", "unsupported", "damaged", "read_failed",
        "seek_failed", "invalid_seek", "cancelled", "timed_out", "limit_exceeded"};

    return boost::json::object{
        {"type",           media_error ? "media" : "output"},
        {"code",
         media_error ? codes.at(static_cast<std::size_t>(media_error->category))
                        : "setup_failed"                   },
        {"detail",         std::move(text.value)           },
        {"detail_limited", text.limited                    },
        {"detail_valid",   text.valid                      }
    };
}

boost::json::value event_value(const app::ControlCompletion& completion)
{
    constexpr std::array statuses{"completed", "failed", "retired"};
    constexpr std::array operations{"open", "metadata"};

    return boost::json::object{
        {"sequence",  std::to_string(completion.sequence)                                  },
        {"operation", std::to_string(completion.request.id)                                },
        {"kind",      operations.at(static_cast<std::size_t>(completion.request.operation))},
        {"status",    statuses.at(static_cast<std::size_t>(completion.status))             },
        {"error",     error_value(completion.error)                                        }
    };
}

} // namespace

boost::json::value completion_value(const app::ControlCompletions& completions)
{
    ResponseArray values;

    for (const auto& completion : completions.values)
        if (!values.append(event_value(completion)))
            break;

    const bool more = values.size() < completions.values.size();
    auto next = completions.next;

    if (more) {
        assert(values.size() != 0);
        next = completions.values[values.size() - 1].sequence;
    }

    return boost::json::object{
        {"values",        std::move(values).release()},
        {"next",          std::to_string(next)       },
        {"more",          more                       },
        {"resynchronize", completions.resynchronize  }
    };
}

} // namespace wiola::remote
