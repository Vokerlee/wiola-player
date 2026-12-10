# Local control adapter

This module owns the external wire boundary. Native player control remains in
`src/app/control`; networking dependencies belong here. The JSON-RPC codec uses Boost.JSON,
with bounded UTF-8 messages and decimal string IDs that retain their full width in clients.

`wiola::control_protocol` owns wire parsing and parameter validation. It can configure through
the `control-protocol` preset or `-DWIOLA_COMPONENTS=control_protocol`, without player, device,
Qt, server or WebSocket dependencies. Its public consumer links only that target. Boost.JSON
is a public dependency because the exported wire values use its types.

Server-side retry/admission belongs to the separate `wiola::control_journal` implementation
target. The journal depends on the codec and bounded queue; the WebSocket server depends on
the journal. A client can therefore use the codec without compiling server state or pulling
the native player into its dependency graph.

The public reply codec returns an owned result, server fault, notification or distinct wire
problem. It preserves canonical 64-bit correlations, uncorrelated parse faults and optional
structured fault data. Responses allow additive fields for compatible version-one evolution,
while conflicting envelope kinds reject. Unknown notification methods remain owned observations
for a client to handle or ignore. Messages are limited to 256 KiB and nesting depth 16; the
smaller request limit does not truncate valid replies. Correlation with a pending request and
validation of method-specific result fields belong to the client connection above this codec.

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

`equalizer.presets` returns the bounded native preset catalog and its current state;
`equalizer.state` returns that state alone. Both accept empty parameters. Catalog entries carry
stable IDs, origin (`builtin`/`saved`), owned user names, optional stable genre keys and mode
compatibility. Builtin names remain empty so clients can localize the genre/Flat labels. Select
a returned ID with `equalizer.apply`; names and display order are not identities. State reports
the current output mode, bypass, matched ID (null for custom sound), string library revision and
whether migrated identities are durable. Detailed DSP programs remain outside these queries.

`queue.list` accepts an optional integer `limit` (1–128) and optional `cursor` copied from a
previous result. Its owned page contains occurrence IDs, selected/installed identity, playback
state, total count, version and continuation. Versions and IDs are canonical decimal strings;
the client passes a cursor unchanged. Queue replacement/reordering or metadata revision changes
reject stale continuation instead of mixing observations from different queue generations.

Rows contain bounded display labels/title/artist/album, not provider locators or DSP state.
Each display field retains at most 1024 UTF-8 bytes, with `text_limited` marking shortening.
An invalid emitted prefix is omitted and `text_valid` is false; the native record is untouched.
The serialized track array uses at most half the response byte allowance, leaving space for
the fixed page metadata and RPC envelope. A shortened page continues after its last emitted
occurrence, even if the native page contained more rows; no entries are silently skipped.
Bounding the wire representation does not yet bound the native source-record copy or search
CPU work; those remain separate application-performance work.

`player.completions` accepts an optional canonical string `after` cursor (default `"0"`). It
reads the native load-outcome history without pumping playback or consuming another reader's
events. Each value carries sequence, original operation ID/kind, completed/failed/retired status
and an optional media/output-setup error. Diagnostics use the same bounded UTF-8 display policy.
`resynchronize` preserves the history owner's overflow/future-cursor signal. If the reply-byte
budget shortens a batch, `more` is true and `next` names the last emitted sequence; drain again
from that cursor. Otherwise `next` is the current native history position, including gaps.

`ResponseArray` owns the shared serialized-array budget for queue and completion pages. It counts
actual JSON bytes including delimiters, rejects a candidate without changing accepted values,
and only advances its byte count after insertion succeeds. The native operation codec chooses
the corresponding semantic continuation; the wire builder never invents or advances a cursor.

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

Subscription intent belongs to the logical session in `SessionBroker`. `session.subscribe` is
validated and journaled there, independently of native playback execution. All fallible reply
preparation precedes publishing the new intent. Replaying a cached acknowledgement never changes
the latest intent, even after reconnect or history eviction. A resumed socket restores the current
session subscription; the socket driver consumes a typed snapshot and never parses a reply to
infer an effect. Unsubscribing also discards a pending coalesced notification before its reply.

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

The command handler is constructed once with a weak player handle and retained by the shared
endpoint state. Idle polling without subscribers performs no allocations. Retaining state across
dispatch also keeps the handler alive if a command retires the endpoint while executing.

`poll()` returns false when the optional service stops or its native owner expires. Explicit stop
joins I/O and closes broker admission independently of audio playback. A shared private state
retains bookkeeping across reentrant native callbacks and prevents a retired facade from being
used by the next command in a batch.

## Connecting to the desktop player

Start the player with `wiola-player --control /private/user/directory/control.json`. The host
atomically publishes `{version, url, token}` in that file and removes its own descriptor on
normal shutdown. Listening stays disabled for an ordinary launch. Open the returned WebSocket
URL, then send these text messages, substituting the token from the descriptor:

```json
{"jsonrpc":"2.0","id":"0","method":"session.open","params":{"version":1,"token":"TOKEN"}}
{"jsonrpc":"2.0","id":"1","method":"player.state"}
{"jsonrpc":"2.0","id":"2","method":"player.pause"}
{"jsonrpc":"2.0","id":"3","method":"session.subscribe","params":{"enabled":true}}
```

Keep the `server` and `client` strings from the opening result. Reconnect with the same opening
message plus `params.resume: {server, client}`. If a command's response was lost, retry its exact
ID, method and parameters after successful resume. Never turn an uncertain command into a new
mutation with a new ID. Each fresh observation uses a new ID: a retry replays its original
snapshot, not a newer one. Correlate responses by ID; state notifications have a `method` and
`params` but no ID, and may arrive between replies.

| Code | Meaning / client action |
| --- | --- |
| `-32001` | Service or connection retired; reconnect/resynchronize before new work. |
| `-32002` | Capacity reached before admission; back off and retry the same request. |
| `-32003` | Authentication rejected; obtain the current descriptor. |
| `-32004` | Result exceeded the reply budget; an effect may already exist, so query state. |
| `-32005` | Session or cached reply unavailable; outcome unknown, query state. |
| `-32006` | An ID was reused with different content; resolve the original request first. |
| `-32007` | A logical client already has a live lease (broker API). |
| `-32008` | Unsupported protocol version. |
| `-32010` | Native rejection; the message names the existing `ControlError`. |
| `-32603` | Execution threw; outcome unknown, query state. |

JSON-RPC parsing/parameter errors use the standard `-32700`/`-32600`/`-32601`/`-32602` codes.
A successful result's `durability` is independent of its `changed` effect: a failed persistence
write does not mean an audible change was rolled back. The driver accepts text requests only;
audio and detailed DSP editing remain outside this control connection.
