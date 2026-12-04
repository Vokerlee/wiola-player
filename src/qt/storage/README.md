# Qt storage

This owner contains the complete QtCore storage mechanisms, typed player settings and the library snapshot adapter. Each implementation sits beside its declaration and [focused tests](tests).

```mermaid
flowchart LR
    Theme[Theme / layout / session clients] --> Files[AtomicFileStore]
    Workflow[Portable persistence] --> Writer[SnapshotWriter adapter]
    Writer --> Store[LibraryStore]
    Catalog[Library snapshot clients] --> Store
    Store --> Json[Library JSON codec]
    Store --> Files
    Json --> Domain[Portable library values]
    Files --> Qt[QtCore native file operations]
```

`wiola::qt_files` owns AtomicFileStore and AtomicOutput. It checks byte limits, returns typed read/write errors and commits complete output atomically. Destruction discards uncommitted output. Consumers supply their own file, byte budget and optional output factory. This target has no catalog serializer dependency.

`wiola::qt_library_store` owns library JSON conversion, stored-schema validation, backup recovery and repository restoration. It depends on the generic file mechanism and portable library values. Stored versions, record validation and recovery behavior are unchanged by the source boundary. Neither target requires widgets or a codec backend.

Application persistence workflows own when a snapshot is accepted or a save is acknowledged. This driver translates and stores snapshots; it does not own playback, GUI lifetime or catalog mutation policy.

`snapshot_writer.hpp/cpp` implements the application-owned SnapshotWriter port over LibraryStore. The adapter translates format/file diagnostics into portable write outcomes at that boundary; detailed load/save diagnostics remain available from LibraryStore. The storage target depends on the writing interface and catalog, without linking the persistence worker implementation.


`settings.hpp/cpp` owns QSettings key conversion for the application playback/queue ports. Link `wiola::qt_settings` and include `<wiola/qt/storage/settings.hpp>`. The adapter exports its actual typed preference and audio configuration dependencies; native path conversion remains a private implementation dependency. PlaybackPreferences publicly links this target because its public declaration owns an adapter. No legacy settings header remains in the parent folder, and stored keys/values are unchanged.

Library restore targets the transactional catalog port, not a particular record store. The composition root chooses the in-memory implementation. Playlist import owns one backend-provided edit, so late parse failures and rejected persistence abandon only touched records rather than copying the full catalog.

The `equalizer/workspace` value stores both A/B slots and the selected slot for every mode.
Its versioned codec rejects an incomplete or invalid collection as a whole; startup falls
back to layout settings, then legacy parametric/graphic preferences. User-visible reset
changes the working mode only. Undo history is intentionally not serialized.

Named EQ presets use their own settings key and a portable `wiola-eq-preset` value schema.
The shared codec is used for library persistence and JSON exchange; the application owns
name/capacity/routing validation. Duplicate names and incomplete collections never produce a
partially restored library. Working EQ reset never removes these saved values.

`EqualizerPresetFile` reads one portable JSON preset with a 1 MiB input bound and writes with
`QSaveFile` atomic replacement. Parsing does not apply the preset or modify the library.
Malformed, future-version, unreadable and oversized inputs are rejected before user state
changes. GUI file dialogs select paths; this adapter owns format validation and file I/O.

A failed named-preset write restores the previous QSettings cache entry (including absence),
not just the application's library snapshot. A later settings flush therefore cannot apply
a deletion or replacement that the user was told had failed.

`QtSoundToolsStore` implements the separate application `SoundToolsStore` port. It owns the
versioned representation of de-esser, rumble and compression settings. Missing, unsupported
or malformed records restore bypassed defaults without rewriting the original record. It
never reads or modifies queue, volume, manual EQ bands, comparison slots or presets.
