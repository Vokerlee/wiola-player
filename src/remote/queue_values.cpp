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

#include "parameters.hpp"
#include "playback_values.hpp"
#include "protocol.hpp"
#include "queue_values.hpp"
#include "summary_text.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <limits>
#include <utility>

namespace wiola::remote {
namespace {

constexpr std::size_t queue_tracks_byte_budget = maximum_response_bytes / 2;
// JSON can escape a source byte using six output bytes. Four display fields plus fixed keys,
// flags and the canonical occurrence ID must always fit at least one entry in a page.
static_assert(4 * maximum_summary_text_bytes * 6 + 512 < queue_tracks_byte_budget);

std::size_t revision(const Parameters& parameters, std::string_view field)
{
    const auto value = parameters.sequence(field);

    if constexpr (sizeof(std::size_t) < sizeof(std::uint64_t)) {
        if (value > std::numeric_limits<std::size_t>::max())
            throw InvalidParameters{};
    }

    return static_cast<std::size_t>(value);
}

boost::json::object version_value(const app::QueueVersion& version)
{
    return {
        {"queue",     std::to_string(version.queue)    },
        {"structure", std::to_string(version.structure)},
        {"metadata",  std::to_string(version.metadata) }
    };
}

boost::json::value cursor_value(const std::optional<app::QueueCursor>& cursor)
{
    if (!cursor)
        return nullptr;

    auto value = version_value(cursor->version);
    value["after"] = std::to_string(cursor->after.value);
    return value;
}

boost::json::value track_value(const app::QueueTrack& track)
{
    std::array text{summary_text(track.resource.label()), summary_text(track.title),
        summary_text(track.artist), summary_text(track.album)};
    const bool limited = std::ranges::any_of(text, &SummaryText::limited);
    const bool valid = std::ranges::all_of(text, &SummaryText::valid);

    return boost::json::object{
        {"id",           std::to_string(track.id.value)},
        {"label",        std::move(text[0].value)      },
        {"title",        std::move(text[1].value)      },
        {"artist",       std::move(text[2].value)      },
        {"album",        std::move(text[3].value)      },
        {"text_limited", limited                       },
        {"text_valid",   valid                         }
    };
}

} // namespace

QueueQuery read_queue_query(const boost::json::object& values)
{
    const Parameters parameters{
        values, {"limit", "cursor"}
    };
    QueueQuery query;

    if (values.contains("limit")) {
        const auto limit = parameters.integer("limit");

        if (limit <= 0 || static_cast<std::size_t>(limit) > app::QueueControl::maximum_page_size)
            throw InvalidParameters{};

        query.limit = static_cast<std::size_t>(limit);
    }

    if (const auto* cursor = values.if_contains("cursor"); cursor && !cursor->is_null()) {
        if (!cursor->is_object())
            throw InvalidParameters{};

        const Parameters fields{
            cursor->as_object(), {"queue", "structure", "metadata", "after"}
        };
        query.cursor = app::QueueCursor{
            {fields.id("queue"), revision(fields, "structure"), revision(fields, "metadata")},
            {fields.id("after")}
        };
    }

    return query;
}

boost::json::value queue_value(const app::QueuePage& page)
{
    boost::json::array tracks;
    std::size_t bytes{};

    for (const auto& track : page.tracks) {
        auto value = track_value(track);
        const auto size = boost::json::serialize(value).size() + 1;

        if (bytes + size > queue_tracks_byte_budget)
            break;

        bytes += size;
        tracks.push_back(std::move(value));
    }

    auto next = page.next;

    if (tracks.size() < page.tracks.size()) {
        assert(!tracks.empty());
        next = app::QueueCursor{page.version, page.tracks[tracks.size() - 1].id};
    }

    return boost::json::object{
        {"version",   version_value(page.version)    },
        {"total",     page.total                     },
        {"selected",  occurrence_value(page.selected)},
        {"installed", identity_value(page.installed) },
        {"playing",   page.playing                   },
        {"tracks",    std::move(tracks)              },
        {"next",      cursor_value(next)             }
    };
}

} // namespace wiola::remote
