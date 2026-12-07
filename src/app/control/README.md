# Player control

`wiola::player_control` is the portable application interface used by basic GUI commands and
native clients. It owns command orchestration and observations; playback, persistence and DSP
retain their existing authorities. Detailed DSP editors use their specialized services.

## Owners and dependencies

```mermaid
flowchart TD
    Clients[GUI and native clients] --> Control[PlayerControl]
    Control --> Playback[PlaybackService]
    Control --> Volume[VolumeControl]
    Control --> Queue[QueueControl]
    Queue --> Workflow[PlaybackQueue workflow]
    Workflow --> Playback
    Control --> Catalog[CatalogControl: optional weak binding]
    Catalog --> Index[SearchIndex]
    Catalog --> Repository[TransactionalRepository]
    Control --> Presets[PresetControl]
    Presets --> Equalizer[EqualizerControl: optional weak binding]
    Equalizer --> Library[EqualizerPresets]
```

The runtime constructs collaborators before its nonmoving `PlayerControl` member. Playback
and volume therefore outlive the facade. Catalog and equalizer bindings use expiring handles;
a client can use the remaining capabilities after either optional owner retires.

All access is serialized on the owner thread. Retain `handle()` rather than a facade reference
in a view or deferred callback; `get()` returns null after retirement. Reacquire after a
reentrant callback. A handle is not a worker-thread lease or permission to retain a raw borrow
across asynchronous work. Query values, command results and resource references are owned.

`observe` returns a move-only subscription, destroyed or reset on the owner thread before its
client state dies. At most 64 subscribers are admitted. Commands never invoke observers inline.
The host pumps playback and then calls `synchronize()` to collect completions and deliver state.
Callbacks may disconnect, subscribe or retire the facade. Delivery retains the current callable,
stops after publisher disposal, and notifies remaining subscribers before rethrowing a callback
exception. New subscribers and nested synchronization are deferred to the next tick.

## Commands and outcomes

`ControlResult` is `std::variant<ControlEffect, ControlError>`, supported consistently by the
project's toolchains. Rejection, application effect and durability are separate facts:

- An audible change followed by a failed preference write remains a changed effect with
  `failed` durability. It is not described as an unchanged operation or rolled back implicitly.
- `saved` means a synchronous store accepted persistence. `pending` means a buffered adapter
  accepted a semantic write; the runtime still owns final flush. `not_required` means no write
  was needed for that operation.
- A load-producing effect carries the engine's original receipt. Admission, installation and
  audible output are distinct. Accepted loading can later fail without replacing installed audio.
- Saved-playlist edits return accepted/unavailable counts, revision and an owned read-only commit
  receipt. Only the persistence owner can publish or cancel that receipt.

| Operation | Target and policy |
| --- | --- |
| `set_playback`, `skip` | Explicit desired state or next/previous step; existing repeat and duplicate-occurrence behavior. |
| `seek` | Installed occurrence plus load generation, captured at gesture start. Finite absolute positions must fit known duration; relative offsets clamp. |
| `set_volume` | Existing listener scale, clamp and boost. Failed persistence retains audible volume; a repeated request can retry saving. |
| `set_repeat`, `set_shuffled` | Explicit states. Repeating shuffle does not reshuffle; existing session persistence remains authoritative. |
| `open_resources`, `open_media` | Owned resources or catalog IDs resolved through the host's cached, nonmutating adapter. No file dialog or disk scan. |
| `open_playlist`, `play_queue` | Explicit playlist/entry or queue occurrence; duplicate media never become interchangeable targets. |
| `append_resources`, `append_media` | Temporary queue; preserve current playback and order, retain its repeat-none policy. |
| `remove_queue`, `clear_queue` | Temporary queue only. Removal validates the entire occurrence batch before editing; clear retains existing stop behavior. |
| `append_playlist`, `remove_playlist_entries` | Explicit saved IDs through the existing transaction/transfer owners; no focused-tab inference or playback mutation. |
| `apply_preset`, `set_equalizer_enabled` | Stable preset identity or explicit bypass state; same native workflow for GUI and other clients. |

Queue selection and installed playback identity are independent. An installed occurrence can
outlive its removal from the queue, including when a replacement is pending or fails. Unavailable
saved entries cannot silently redirect a requested entry to another song. Owned accepted resources
remain valid if the source playlist is later deleted. A visible sort/filter does not rewrite a
saved-playlist playback request.

Saved edits distinguish no applicable edit from a rejected save. Unexpected programming exceptions
propagate rather than inventing rollback facts. Hosts publish repository edits through transactions
and keep the supplied search index maintained. Resolver callbacks are short cached conversions;
they must not perform I/O or publish mutations.

## Queries and completion delivery

`state()` reads current facts without pumping or writing. Admission comes from playback itself.
Clients retain owned observations and copy callback values when needed beyond the call.

| Query | Bounds and continuation |
| --- | --- |
| `search` | At most 128 owned title/artist/album summaries, in MediaId order. Terms and filter counts are bounded; cursor binds normalized query, index revision and catalog incarnation. |
| `playlists`, `entries` | At most 128 summaries/ordered entries. Cursors bind repository revision and catalog incarnation; entry cursors also bind playlist. Duplicates retain entry IDs. |
| `queue` | At most 128 occurrence summaries in actual playback order. Cursor binds queue incarnation, structural/metadata revisions and continuation occurrence. |
| `preset_catalog`, `preset_state` | At most thirteen builtins and 128 saved sounds. Owned labels, opaque IDs and compatibility; no artwork or DSP-program export. |
| `completions(after)` | Independently readable history of 64 load outcomes. Expired/future cursors and upstream overflow explicitly request resynchronization. |

Changed queries, revisions or owner incarnations reject stale cursors. Queries do not activate
GUI tabs. Each completion reader has its own cursor; readers never steal another client's events.
Logical retirement differs from driver cancellation, failure and successful installation. Metadata
outcomes are outside the basic control vocabulary.

Playlist summary reads avoid materializing entry lists in the indexed repository, while existing
repository adapters retain a compatible default implementation. Pages keep at most the requested
limit plus one internal continuation probe. Idle synchronization collects completions without
constructing full state when no subscribers remain. Search still scans the existing index on the
owner thread: bounded result memory does not imply constant CPU time.

## Preset identity and scope

IDs are independent of translated names. Builtin IDs have stable explicit keys. Saved sounds have
opaque IDs preserved across rename/reorder; save/import/copy creates a fresh identity. A deleted
and recreated name cannot retarget an outstanding request. `Custom sound` is an observation of an
unmatched program, not an action that relabels unchanged audio. Flat remains an explicit action.

A request captures output mode and A/B slot. A basic caller defaults to all routes of that output;
the editor supplies a typed linked/channel route. Stale mode, comparison or routing rejects before
mutation. Builtin/Flat selection replaces manual bands while preserving bypass, tone, listening
options, other modes and inactive comparison. All affected routes form one candidate and undo
edit. Saved presets apply the authored full program, including routing, while preserving bypass.

Matching belongs to the native workflow. Saved sounds in persisted order win identical-program
matches, followed by builtin catalog order. Bypass does not change preset identity. Whole-output
and editor-route observations cache by immutable program, captured scope, channel count and
library revision; manual edits, undo, A/B changes and library commits invalidate the match.

Preset application finishes temporary band audition even for an otherwise idempotent request.
That audible cleanup does not create another history edit or write. Semantic writers may retire
the entire composition; returned effects contain captured facts rather than later owner reads.

Preset files retain the version-one envelope with an optional identity field so older readers
still recognize names and sounds. Version-two files are also accepted. Legacy sounds receive IDs
when loaded; a migration write returning false or throwing leaves sounds usable with non-durable
session identities until a successful library commit. Invalid or duplicate identities are rejected
without rewriting the stored library.

## Host adapters and shutdown

Basic Qt widgets translate user gestures into native commands and present outcomes. They do not
supply alternate matching, playback or queue-write policy. Captured document requests own their
IDs/resources across modal prompts. Advanced DSP, reorder and other specialized editors retain
their existing services.

`QueueSettings` owns automatic session persistence, independently of any window. Its revision,
selection and options key suppresses unchanged writes; explicit save/flush retries failed writes.
Qt preference stores report buffered durability. Explicit shutdown closes admission, persists
preferences and drains required library work before optional final native observation delivery.
Destruction skips optional delivery. Callback disposal, retryable failures and exceptions remain
explicit at these boundaries.

## Build and verification

The standalone consumer supplies passive drivers, repository and preference stores. It exercises
the full native contract without Qt, concrete codec/device factories or GTest:

```sh
cmake -S . -B build-control -DWIOLA_COMPONENTS=player_control -DENABLE_UNIT_TESTS=OFF
cmake --build build-control --target player_control_consumer_test
ctest --test-dir build-control -R '^PlayerControl.Consumer$' --output-on-failure
```

See [the consumer](tests/consumer.cpp) and the operation-specific tests in [tests](tests).
This is a test artifact rather than a shipped CLI or transport. With
`WIOLA_BUILD_BENCHMARKS=ON`, `player_control_benchmark` reports bounded query and idle-delivery
workloads. Compare equivalent Release builds on the same machine; timings are evidence, not
flaky test thresholds. Coverage and sanitizer qualification use the ordinary repository tools.
