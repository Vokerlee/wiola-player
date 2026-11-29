# Audio

This component owns render/output contracts and portable processing. Public headers, complete implementations and focused tests live together. Device construction belongs to the miniaudio driver; the PCM queue/render bridge belongs to playback. No Qt, codec SDK or device backend is required to configure or test this component.

```mermaid
flowchart LR
    Driver[Output driver] --> Output[Source / Output / OutputConnection / Stage]
    Processing[ProcessingChain and stages] --> Output
    Equalizer[Equalizer facade] --> Private[Private parameter banks / processor / biquads]
    Processing --> Equalizer
    Playback[Playback render bridge] --> Output
    Output --> Media[Media and ownership contracts]
```

`wiola::audio_output` is header-only. Include `<wiola/audio/source.hpp>`, `<wiola/audio/output.hpp>`, `<wiola/audio/output_connection.hpp>` or the pure `<wiola/audio/stage.hpp>` processing port. The output target has no built-in processing dependency.

`wiola::audio_dsp` supplies the built-in processing chain, equalizer, volume and output sanitizer. Its public configuration uses media/quantity values. Include the corresponding `<wiola/audio/...>` header and link `wiola::audio_dsp`. The separate target keeps output drivers independent of processing implementation.

`Stage::process` and `Source::render` are bounded nonthrowing real-time operations: no allocation, locking, I/O or destruction of owned resources. The control thread calls `Stage::prepare` to allocate independent configuration while existing callbacks may continue. The `Stage::prepare(stage_lease, spec)` facade retains the stage and binds its candidate to the current configuration version. Discard preserves current processing. Stop callbacks before its nonthrowing, idempotent `commit`; retire the token on the control thread. `configure` remains the immediate prepare/commit convenience for already stopped output. Stateless stages return a null preparation. A ProcessingChain is a composite Stage and prepares every child before any child changes. A chain retains its fixed stages. Chain readiness checks every child before any child is committed. Gain controls follow their documented control-thread/publication rules.

Claim and release output control on the setup thread. Moves leave the prior holder inert; another claim while one is held is inert. An inert preconstructed `OutputConnection` may call `try_acquire` on the setup thread after prior playback joins/releases its claim. This never steals a live claim and repeated acquisition of its own claim is inert. Playback workers do not mutate the claim. Bare control destruction only returns the claim. `OutputConnection` additionally stops the output and waits for callbacks; declare it after source ownership so reverse destruction quiesces readers before releasing storage.

`Equalizer` hides its parameter publication/filter-history implementation behind one owned implementation. Stream reconfiguration prepares complete replacement processing storage before committing; a failed preparation preserves the active state and history. Its configuration references remain valid for the equalizer's lifetime. Processing and gain updates add no allocation; destruction/reconfiguration stay outside callbacks. The [processing guide](processing/README.md) describes thread ownership.

Configure with `-DWIOLA_COMPONENTS=audio`. CMake declares the output/processing targets and their headers. [Tests](tests/README.md) run through ordinary CTest executables linked to those targets.

The private relay and stage/source bridge belong to playback's buffering/render implementation. They are not part of this component's public DSP API. The playback kernel consumes Source/Output/Stage ports without linking the built-in processing archive.

The [miniaudio adapter](miniaudio) implements Output and owns native device callbacks. It is built only with the assembled application; selecting the portable audio component does not prepare that SDK. [Device tests](miniaudio/tests) live with the adapter. Interfaces and implementations share this audio owner: output contracts are here, processing headers sit beside processing implementations, and backend code stays in its named subfolder. All audio contracts, processing implementations and output backends share this owner.

Source files are organized by responsibility. Each target provides its own `wiola/audio/...` include root through build-only forwarders to the authored headers, preserving diagnostics, dependency tracking and compiler coverage.

Output ownership uses `core::Lease<Output>`. `Output::acquire(output)` returns a move-only exclusive control that retains that output node and its dependencies. A competing claim is inert. `OutputConnection` retains a device even while waiting to acquire it and stops callbacks before releasing its claim. Control operations retain ownership across reentrant handle disposal. Claim/release remains a serialized lifecycle operation; leases do not make device state arbitrarily thread-safe.

A driver factory receives a Source reference while a graph node retains that source. The driver may use direct references in its callback; ownership operations and final destruction stay outside the real-time render callback. Independent clients must declare the same dependency with `Lease::dependent`, rather than make an owned driver around an unowned source.

ProcessingChain construction requires non-null stage leases and owns those dependencies directly. Applications do not need an extra retaining factory around the chain. Rendering iterates existing leases by const reference, with no ownership changes or reference-count operations in the callback.

Prepare/configure through `Stage::prepare(stage_lease, spec)` and `Stage::configure(stage_lease, spec)`. Driver implementations override the private `prepare_change` hook. The facade retains the actual stage and versions each nonempty candidate; preparation destruction retires the driver candidate before its owner. `ready()` preflights the whole chain, and `commit()` rejects stale or already applied candidates without partial application. Candidate builders/activation are serialized control operations and must not invoke callbacks that reenter configuration. Stateless preparation still returns null without a retention wrapper. Rendering keeps its existing direct, allocation-free interface.

`Output::quiesce` transfers/acquires the exclusive control claim, actually stops the device and waits for callbacks, then issues a move-only `Output::Quiescence`. The token pins the device and prevents restart while wiring changes. It cannot be constructed from an unchecked boolean. A joined worker's `OutputConnection` can issue or adopt the same permission; adoption validates output identity and preserves both sides on failure. Quiescing publishes the previous controller as inert before backend callbacks can dispose it reentrantly.

`OutputProgress` separates monotonic callback-rendered material from optional presentation position and explicit pending/estimated/confirmed drain status. Silence padding is never material. A transport accounts for its PCM queue before asking whether the driver's rendered material has drained. Drivers without a presentation clock report absence; the player then exposes callback progress as its documented fallback. Native miniaudio drain uses negotiated period/converter buffering and elapsed steady time, explicitly as an estimate. No hardware presentation cursor is claimed.

`RenderClock` is a single-producer callback clock with nonblocking observations. Nonempty material extends an estimated drain deadline; silence cannot keep EOF pending forever. Counter/deadline arithmetic saturates, and discard retires pending buffering without resetting the global material coordinate. Tests supply time values directly and separately exercise cross-thread publication and allocation-free callback operations.

A `Stage` is a fixed-rate, frame-preserving processor with no queued lookahead or separately emitted tail. EOF ends its source timeline. `reset()` discards discontinuity history without changing authored settings or allocating; it runs only after callbacks stop. A held `Output::Quiescence` capability exposes `reset_stream()` to propagate that operation through the bound render source and processing chain while restart remains excluded. Pause/resume preserves history. Seek, replay and source replacement reset it. Native reset also retires the old estimated drain deadline without resetting the material counter.
