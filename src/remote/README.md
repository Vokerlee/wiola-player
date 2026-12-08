# Local control adapter

This module owns the external wire boundary. Native player control remains in
`src/app/control`; networking dependencies belong here. The JSON-RPC codec uses Boost.JSON,
with bounded UTF-8 messages and decimal string IDs that retain their full width in clients.

Protocol version 1 uses JSON-RPC 2.0 envelopes. `session.open` reserves ID `"0"`; ordinary
requests require positive IDs. Batches and command notifications are rejected so every admitted
command has a correlated outcome. Invalid JSON has a null response ID. Unknown envelope fields
and unsupported envelope versions reject before command dispatch. Maximum request size is
16 KiB, nesting depth 16, and method length 64 bytes.

The `remote_control` portable component builds independently of Qt and concrete audio drivers.
The ordinary `player_control` component does not fetch networking dependencies. Full builds can
exclude the adapter with `WIOLA_BUILD_REMOTE_CONTROL=OFF`.

## Native dispatch

The owner-thread dispatcher translates `player.state`, `player.play`, `player.pause`,
`player.stop`, `player.next`, `player.previous`, `player.volume`, `player.shuffle`,
`player.repeat`, `player.seek`, `equalizer.enabled` and `equalizer.apply` into existing
`PlayerControl` calls. Explicit desired states remain idempotent. Seek includes the installed
occurrence and load generation; delayed input cannot seek an unrelated replacement.

Parameters are checked before calling the native owner. Unknown fields reject rather than
silently accepting a misspelling. Domain rejection and effect durability retain their native
meaning. An unexpected exception reports an unknown outcome and asks the client to query state;
it does not claim that a partially applied command was rolled back. No borrowed native result
is retained by the wire codec.
