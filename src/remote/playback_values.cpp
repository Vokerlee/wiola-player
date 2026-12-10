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

#include "playback_values.hpp"

#include <array>

namespace wiola::remote {

boost::json::value occurrence_value(std::optional<engine::QueueEntryId> occurrence)
{
    return occurrence ? boost::json::value{std::to_string(occurrence->value)}
                      : boost::json::value{};
}

boost::json::value identity_value(std::optional<engine::PlaybackIdentity> identity)
{
    if (!identity)
        return nullptr;

    return boost::json::object{
        {"occurrence", std::to_string(identity->occurrence.value)},
        {"generation", std::to_string(identity->generation)      }
    };
}

boost::json::value state_value(const app::PlayerControlState& state)
{
    constexpr std::array states{"idle", "playing", "paused", "ended", "stopped", "faulted"};
    constexpr std::array repeats{"none", "track", "all"};
    const auto& playback = state.playback;
    boost::json::object value{
        {"state",          states.at(static_cast<std::size_t>(playback.state))},
        {"playing",        playback.playing                                   },
        {"loaded",         playback.loaded                                    },
        {"seekable",       playback.seekable                                  },
        {"accepting",      state.accepting                                    },
        {"position",       playback.time_played.seconds()                     },
        {"duration",
         playback.total_time ? boost::json::value{playback.total_time->seconds()}
                                : boost::json::value{}                        },
        {"occurrence",     occurrence_value(state.occurrence)                 },
        {"installed",      identity_value(playback.identity)                  },
        {"volume",         state.volume_position                              },
        {"volume_maximum", state.volume_maximum                               },
        {"boosted",        state.boosted                                      },
        {"shuffle",        state.shuffled                                     },
        {"repeat",         repeats.at(static_cast<std::size_t>(state.repeat)) }
    };
    return value;
}

} // namespace wiola::remote
