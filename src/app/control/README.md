# Player control

Portable listener commands and application outcomes live here. The current contract separates
rejection from completed effects and persistence: an audible change whose settings could not
be saved is an effect with failed durability, not an unchanged/rejected command. Loading is
asynchronous and retains the playback owner's separate receipt/outcome contract.

```mermaid
flowchart LR
    Client[GUI or native client] --> Contract[Typed intent and result]
    Contract --> Owner[Existing application workflow]
    Owner --> Result[Effect and persistence facts]
    Result --> Client
```

`wiola::player_control` supplies the qualified headers. The ordinary consumer builds without
Qt, concrete media/device backends, AI or networking libraries. The component adds operations
as their actual application handlers are implemented; it does not enumerate widgets or
advertise unimplemented capabilities. Detailed DSP editing remains with its existing owner.

The discriminated result uses `std::variant` so the supported Clang/libstdc++ and Windows
toolchains expose the same contract without another expected-compatibility library.

`PlayerControl` is a nonmoving member of the application's preferences aggregate. Its
playback/volume collaborators are structurally owned by that runtime and outlive it. This is
an explicit short-call borrowing contract, not independent shared ownership. Clients that
outlive a view retain `handle()`; acquiring it on its owner thread returns null after facade
retirement. It must not be dereferenced on a worker or across a reentrant callback.

`state()` copies current facts from the same existing playback/volume controls and exposes
queue occurrence separately from the playback snapshot. It performs no pump, settings write
or mutation. Admission is read from the playback service, not mirrored in a second flag.

`set_playback` receives an explicit playing/paused/stopped intent. Repeated accepted states
are unchanged effects, never inverse toggles. A closed runtime or unavailable transport is
rejected. The synchronous result describes the control-state change, not acknowledgement
that audio reached a device. An accepted start can fail asynchronously; clients continue
observing playback state and receive the fault. The GUI's play/pause and stop
commands use this same handler. Transport mutations preserve occurrence identity and do not
write preferences. Loading and rendering remain with their existing owners.

`skip` delegates next/previous to the existing playback order. It retains duplicate occurrence
identity, repeat-track restart and repeat-all wrapping. A successful step can start a load;
its result is not a decoder/output completion. The facade introduces no alternate ordering,
repeat or immediate queue-persistence policy. The GUI navigation buttons use this handler.

`seek` targets the installed occurrence and load generation reported by the playback snapshot.
That identity differs from queue selection during an asynchronous replacement and changes even
when a repeat/reload installs the same occurrence again. Absolute positions must be finite and
inside the reported duration; relative offsets clamp to its boundaries. Unknown-duration or
nonseekable streams are explicitly unavailable through this bounded listener interface.
Acceptance queues the seek; it is not decoder acknowledgement. The GUI captures the displayed
identity/duration at gesture start and submits the same request, preserving keyboard,
accessibility and cancellation behavior without retargeting a delayed drag.

`set_volume` uses the existing listener scale, clamp and boost policy. It reports accepted
state separately from persistence. A failed write keeps the audible value; retrying the same
value attempts the save again. Shutdown rejects the command before touching either owner.

`set_repeat` and `set_shuffled` accept explicit states. Repeating shuffle does not reshuffle
the queue. The original queue owner preserves occurrences and handles its permutation; the GUI
only translates a repeat-cycle gesture. Queue options retain their existing session-flush
persistence policy rather than introducing a second immediate settings writer.

Load-producing effects carry the engine's original receipt. The host calls `synchronize()`
after its playback pump; it alone drains engine outcomes. `completions(after)` returns owned
results independently to each client. The history retains 64 results. An expired/future cursor
or engine history overflow explicitly requests resynchronization from `state()` and a fresh
cursor. Retired logical loads are distinguished from decoder failure and successful install;
physical driver cancellation may still be in progress. Installation does not acknowledge
audible output. Metadata outcomes remain outside the basic control vocabulary.

`observe` returns a move-only subscription. Destroy/reset it on the owner thread before its
client state dies. Delivery happens at `synchronize`, after command completion collection.
Callbacks may disconnect themselves/others, subscribe new clients or retire the facade. New
subscribers start next tick; nested synchronization is deferred to that tick. Delivery retains
the active callable, stops if the publisher dies, and notifies remaining clients before
rethrowing client exceptions. Values are owned snapshots; copy them to retain them. There are
at most 64 subscribers and no unbounded notification queue. Commands do not invoke observers
inline. The host retains its existing scheduling cadence and guards reentrant host disposal.

The optional `CatalogControl` is structurally owned by the library runtime; the player holds
its expiring owner-thread handle. Search reads the current maintained index without scanning
disks or starting playback. Owned summaries contain resolved title/artist/album and media ID,
not full records or artwork. Pages contain at most 128 matches in MediaId order; cursors bind
the normalized query, index revision and catalog incarnation. A changed query/revision/catalog
is rejected rather than reinterpreting a cursor. Terms and filter counts are bounded. The
existing index matching and normalization are reused; the bounded path avoids the full-match
cache used by existing GUI filtering.

`playlists` returns saved playlist summaries and `entries` returns an explicit playlist's
ordered occurrences, preserving duplicate media entries. Both are bounded to 128 results
and bind cursors to repository revision and catalog incarnation; entry cursors also bind
the playlist. Queries never create/activate document tabs. Deleted targets, changed pages
and absent/retired catalog capabilities have distinct outcomes.

`queue` returns at most 128 owned occurrence summaries in actual playback order. Cursors
are bound to this queue incarnation and its structural/metadata revisions; their continuation
is an occurrence ID, never a public row index. Queue selection, installed load identity and
actual playing state remain separate, including while a replacement is pending or fails.
No artwork buffers or full catalog records are copied into these pages.

`open_resources` accepts owned resolved references; `open_media` resolves explicit catalog IDs
through the host's nonmutating cached resource adapter. Neither consults the focused tab or
chooses files. Both use `PlaybackQueue` and return its engine receipt, accepted/unavailable
counts and separate save state. `pending` means a buffered adapter accepted the write; it is
not a claim that disk persistence completed. Queue save callbacks are retained through their
call; the facade is rechecked before collecting completions after reentrant persistence.
The GUI captures file-dialog results and schedules metadata display work outside this service.

`open_playlist` captures a saved playlist and optional entry ID, reusing the existing queue
resolution/selection workflow. Repeated media entries stay distinct and unavailable entries
do not shift a requested occurrence to another song. The result carries accepted/skipped
counts, the final selected load receipt and persistence facts. Accepted resource references
remain owned if the saved source is later deleted. A visible browser sort/filter never
changes this saved-playlist request. The GUI uses the same operation. Resource resolvers
are short, nonmutating cached conversions; they must not perform I/O or publish mutations.

`append_resources` and `append_media` target the temporary play queue. They preserve the
loaded/playing occurrence and existing order while retaining the temporary-queue repeat-none
policy. A receipt appears only if append starts a new load for an empty queue. Saved playlists
are untouched; accepted/unavailable counts and persistence come from the same native path
used by file dialogs, context menus and workspace selections.

`remove_queue` validates an explicit batch of distinct occurrence IDs before editing, then
resolves each current index on the serialized owner thread. Stale/invalid batches cannot
partly remove unrelated entries. The original playing-item removal behavior is preserved;
the installed occurrence can outlive its membership in the queue. Persistence and completion
retirement use the same path as other queue edits.

`clear_queue` always targets the temporary queue and retains the existing session-stop
behavior. An empty clear is stable but can retry an earlier failed settings write. Closing
admission rejects it before mutation or persistence. It never consults or clears a visible
saved playlist.

Saved-playlist append/removal use explicit playlist/entry/media IDs through the existing
transaction and transfer owners. They never use the focused tab or change playback. Duplicate
media remain distinct occurrences; stale removal batches reject before commit. An absent
transfer commit means no applicable edit, whereas a rejected commit reports an unchanged
effect with failed persistence. Accepted asynchronous writes expose their owned revision and
read-only commit receipt independently of the facade lifetime. Only the persistence owner
retains completion publication/cancellation authority. Receipt observation remains owner-thread
work; retain owned results and capture weak client state in callbacks. Unexpected programming
exceptions propagate rather than inventing rollback facts. Hosts must publish catalog edits
through repository transactions and keep the supplied search index maintained.

Preset catalogs contain at most thirteen builtins and 128 saved sounds. IDs are independent of
localized labels. Catalogs own names and report current-mode compatibility without exporting
DSP programs. Saved sounds in persisted library order win identical-program matches, followed
by builtin catalog order. Bypass does not change sound identity. The optional EQ binding expires
when its owner retires; opening an editor window is unnecessary for queries.

Preset application captures the current output mode and A/B slot. A basic caller defaults to
all routes of that output; the editor supplies a typed linked/channel route instead. Stale
mode, slot or routing contexts reject before mutation. Builtin/Flat application replaces only
manual bands, preserving bypass, tone, listening options, other modes and inactive comparison.
All route changes form one candidate and one undo edit; no channel-selector clicks are simulated.

Saved preset selection resolves only its opaque ID, checks the captured output mode and applies
the authored full program (including linked/independent routing). It preserves current bypass.
Deleting/recreating a name cannot retarget an outstanding request to a different library entry.

Preset matching belongs to the native workflow. Whole-output and editor-route observations
cache by immutable program version, captured scope, channel count and saved-library revision.
Manual edits, undo, A/B changes and library commits invalidate the relevant match; repeated
state delivery does not copy or compare full programs. Control subscriptions include owned
preset state. Editors only translate the resulting catalog and identity into labels.

EQ bypass is an explicit idempotent basic command. It changes only the enabled flag of the
current output mode and active comparison; preset identity describes the authored sound and
remains meaningful while bypassed. Selecting another preset preserves bypass.

Native synchronous preference stores report saved writes. Buffered Qt preference writes report
pending; the runtime owns final flush diagnostics. Result facts are captured before semantic
writers that may dispose a client. Explicit host shutdown closes admission, persists preferences
and drains required library work before final native observation delivery. Destruction omits
optional control delivery; retryable shutdown failures and callback exceptions remain explicit.

Basic Qt widgets submit native commands and present outcomes. Automatic queue persistence is
owned by QueueSettings and pumped by the application host, independent of any window title or
selection repaint. Its revision/selection/options key suppresses unchanged writes; explicit
save/flush remains the retry authority. Detailed editors retain specialized services.

The standalone consumer exercises the complete native surface with supplied passive drivers,
a repository and preference stores. Configure with `-DWIOLA_COMPONENTS=player_control` and
`-DENABLE_UNIT_TESTS=OFF`, build target `player_control_consumer_test`, then run CTest case
`PlayerControl.Consumer`. It needs no Qt, concrete codec/device factory or GTest. The consumer
is a test artifact; it does not add a shipped command-line client or transport.

Resource costs: pages retain at most 128 requested values plus one internal continuation probe.
Playlist summaries use the repository's bounded owned read and do not materialize entry lists
in the indexed native adapter. Existing adapters retain a compatible default read. Idle control
synchronization still collects completion outcomes, but obtains only the pending request ID
and builds no owned state when no subscribers remain. Subscriber admission stays bounded at 64.

With `WIOLA_BUILD_BENCHMARKS=ON`, `player_control_benchmark` reports repeatable native workloads
for a 100,000-entry catalog and idle delivery with an 8 KiB resource label. Compare the same
release build and machine; reported timings are evidence, not test thresholds. Search matching
still scans the existing index on the owner thread; result limits do not claim constant CPU time.

Failed preset requests restore the frontend's accepted native identity; they do not leave a
requested-but-rejected badge selected. Migration writes that return false or throw leave legacy
sounds usable with non-durable session identities until a successful library commit. Semantic
writers may retire the entire control composition; returned effects contain captured facts,
and later mode changes cannot redirect an already captured preset intent.
