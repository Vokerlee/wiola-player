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

## Session and retry journal

`SessionBroker` separates thread-safe network admission from owner-thread execution. Each
connection has a generation lease; a late disconnect cannot retire a newer connection. Resume
requires the original server epoch and client ticket. Missing/evicted sessions and another
server incarnation return unknown outcomes, never an implicit new session.

Request IDs increase per logical client. A retained request can be retried only with identical
method/parameters; its response is replayed without another native effect. An older evicted ID
returns uncertainty and is never admitted again. Pending retries share one admission. Only one
connection may hold a client ticket at a time.

Limits are eight retained clients, 32 queued commands, 32 journal entries per client and a
4 MiB global serialized journal budget. Busy admission does not advance the ID high-water mark.
Disconnected clients with pending work cannot be evicted. The owner drains at most eight
commands per call so networking cannot monopolize its event loop. History eviction can shorten
the retry window; clients must handle uncertainty explicitly rather than automatically retrying
non-idempotent operations under another ID.

Explicit close cancels queued work. Destruction closes admission without optional callback
delivery. A running command retains its owned bookkeeping through owner disposal. This is
bounded duplicate suppression within a live service, not an exactly-once guarantee across crashes.

Completed replies are immutable shared packets. The journal and an asynchronous writer can
retain the same bytes across cache eviction or owner retirement. Replay does not copy the wire
payload. Result storage and failure/cancellation packets are allocated before admission; the
execution boundary can publish its terminal packet without allocating another buffer.

The pending handoff uses the foundation's fixed-capacity owned FIFO. It publishes only after
all fallible preparation succeeds. Detaching queued ownership during close/destruction does
not allocate, including when a native command retires its complete composition under memory
pressure. The queue primitive supplies no synchronization; the broker's existing mutex protects
the entire admission transaction.

## Loopback WebSocket driver

`control_transport` builds the codec, journal and socket driver without Qt or the player.
`remote_control` additionally links the native dispatcher. The driver binds only IPv4 or IPv6
loopback, on an ephemeral port by default. `info()` returns an owned URL and a cryptographically
random bearer token. No token is written to a log or put in a URL. An embedding host decides how
to give those credentials to its client.

The first text request is `session.open` with `version: 1` and `token` parameters. A reconnect
also supplies `resume: {server, client}` from the first response. Authenticated takeover replaces
the old connection lease without reexecuting journaled requests. Browser origins require an
explicit exact allowlist match; native clients omit Origin. HTTP upgrade/authentication and
idle timeouts, frame size, connections and outgoing buffers are bounded. Slow clients are
retired without blocking the native owner. State notifications coalesce to the latest snapshot.

Stopping the driver disconnects sockets and joins its I/O thread. It leaves the broker and its
retry journal alive so a host can restart transport independently. The whole service owner must
also close the broker when shutting down. Network handlers never dereference `PlayerControl`;
the host drains the broker on its native owner thread. Audio never passes through this driver.

## Native service owner

`PlayerEndpoint` composes the native dispatcher, retry journal and loopback driver. Its host calls
`poll()` after the existing player pump on the same owner thread. Commands remain bounded to a
batch of eight; the I/O thread never reads or mutates native services. Optional subscriptions
publish owned playback snapshots at most every 100 ms by default, and unchanged snapshots are
not reserialized when no subscriber exists. Clients query current state after opening/resuming;
notifications are coalesced observations, not a durable event log.

`poll()` returns false when the optional service stops or its native owner expires. Explicit stop
joins I/O and closes broker admission independently of audio playback. A shared private state
retains bookkeeping across reentrant native callbacks and prevents a retired facade from being
used by the next command in a batch.
