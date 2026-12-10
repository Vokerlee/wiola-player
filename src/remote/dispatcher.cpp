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

#include "dispatcher.hpp"
#include "parameters.hpp"
#include "preset_values.hpp"

#include <array>
#include <utility>

namespace wiola::remote {
namespace {

template<typename Value>
Value query_value(app::ControlQuery<Value> result)
{
    if (const auto* error = std::get_if<app::ControlError>(&result))
        throw *error;

    return std::get<Value>(std::move(result));
}

boost::json::value occurrence(std::optional<engine::QueueEntryId> id)
{
    return id ? boost::json::value{std::to_string(id->value)} : boost::json::value{};
}

boost::json::value effect_value(app::ControlResult result)
{
    if (const auto* error = std::get_if<app::ControlError>(&result))
        throw *error;

    const auto& effect = std::get<app::ControlEffect>(result);
    constexpr std::array durability{"not_required", "pending", "saved", "failed"};
    boost::json::object value{
        {"changed",              effect.changed                                            },
        {"durability",           durability.at(static_cast<std::size_t>(effect.durability))},
        {"accepted",             effect.accepted_count                                     },
        {"unavailable",          effect.unavailable_count                                  },
        {"persistence_revision", std::to_string(effect.persistence_revision)               }
    };
    if (effect.operation)
        value["operation"] = std::to_string(effect.operation->id);
    return value;
}

boost::json::value execute(app::PlayerControl& player, const Request& request)
{
    const auto& name = request.method;
    const auto& values = request.parameters;
    if (name == "player.state") {
        const Parameters parameters{values, {}};
        return state_value(player.state());
    }
    if (name == "player.play" || name == "player.pause" || name == "player.stop" ||
        name == "player.next" || name == "player.previous") {
        const Parameters parameters{values, {}};
        if (name == "player.next" || name == "player.previous")
            return effect_value(player.skip(name == "player.next" ? app::TrackDirection::next
                                                                  : app::TrackDirection::previous));
        const auto intent = name == "player.play" ? app::PlaybackIntent::playing
            : name == "player.pause"              ? app::PlaybackIntent::paused
                                                  : app::PlaybackIntent::stopped;
        return effect_value(player.set_playback(intent));
    }
    if (name == "player.volume") {
        const Parameters parameters{values, {"position"}};
        return effect_value(player.set_volume(parameters.integer("position")));
    }
    if (name == "player.shuffle") {
        const Parameters parameters{values, {"enabled"}};
        return effect_value(player.set_shuffled(parameters.flag("enabled")));
    }
    if (name == "player.repeat") {
        const Parameters parameters{values, {"mode"}};
        const auto mode = parameters.text("mode");
        if (mode != "none" && mode != "track" && mode != "all")
            throw InvalidParameters{};
        return effect_value(player.set_repeat(mode == "none" ? engine::RepeatMode::none
                : mode == "track"                            ? engine::RepeatMode::track
                                                             : engine::RepeatMode::all));
    }
    if (name == "player.seek") {
        const Parameters parameters{
            values, {"occurrence", "generation", "seconds", "relative"}
        };
        const app::SeekRequest seek{
            {{parameters.id("occurrence")}, parameters.id("generation")},
            units::Time{parameters.number("seconds")},
            parameters.flag("relative") ? app::SeekMode::relative : app::SeekMode::absolute
        };
        return effect_value(player.seek(seek));
    }
    if (name == "equalizer.enabled") {
        const Parameters parameters{values, {"enabled"}};
        return effect_value(player.set_equalizer_enabled(parameters.flag("enabled")));
    }
    if (name == "equalizer.presets") {
        const Parameters parameters{values, {}};
        return preset_value(query_value(player.preset_catalog()));
    }
    if (name == "equalizer.state") {
        const Parameters parameters{values, {}};
        return preset_value(query_value(player.preset_state()));
    }
    if (name == "equalizer.apply") {
        const Parameters parameters{values, {"id"}};
        return effect_value(player.apply_preset({parameters.text("id")}));
    }
    throw Fault{request.id, -32601, "Unknown method"};
}

} // namespace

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
        {"occurrence",     occurrence(state.occurrence)                       },
        {"installed",      nullptr                                            },
        {"volume",         state.volume_position                              },
        {"volume_maximum", state.volume_maximum                               },
        {"boosted",        state.boosted                                      },
        {"shuffle",        state.shuffled                                     },
        {"repeat",         repeats.at(static_cast<std::size_t>(state.repeat)) }
    };
    if (playback.identity) {
        value["installed"] = boost::json::object{
            {"occurrence", std::to_string(playback.identity->occurrence.value)},
            {"generation", std::to_string(playback.identity->generation)      }
        };
    }
    return value;
}

std::string dispatch(app::PlayerControl::Handle player, const Request& request)
{
    auto* owner = player.get();
    if (!owner)
        return encode_fault({request.id, -32001, "Player unavailable"});
    try {
        return encode_result(request.id, execute(*owner, request));
    } catch (const InvalidParameters& error) {
        return encode_fault({request.id, -32602, error.what()});
    } catch (app::ControlError error) {
        constexpr std::array names{"unavailable", "shutting_down", "invalid_argument",
            "stale_target", "not_found", "incompatible_mode"};
        return encode_fault({request.id, -32010, names.at(static_cast<std::size_t>(error))});
    } catch (const Fault& error) {
        return encode_fault(error);
    }
}

} // namespace wiola::remote
