# Playback kernel

This component owns Session, queue observations, decoder loading, metadata applicability, buffering and transport. The application supplies media, output construction and processing through public C++ ports. Built-in equalizer/volume composition belongs to the application; the kernel requires no DSP archive, Qt, FFmpeg or miniaudio.

```mermaid
flowchart LR
    App[Application commands / observations] --> Session[Public Session facade]
    Session --> Private[Private orchestration]
    Private --> Queue[Queue / QueueView]
    Private --> Loading[Decoder loading]
    Private --> Metadata[Metadata applicability / worker]
    Private --> Pipeline[Owned per-track pipeline]
    Pipeline --> Transport[Transport / PCM buffering]
    Pipeline --> Render[Source / Output / Stage ports]
    Loading --> Media[MediaProvider / MediaAsset / AudioDecoder]
    Metadata --> Media
```

Link `wiola::playback` and include `<wiola/playback/session.hpp>` for the complete kernel. Session's opaque implementation owns its workers, queue, outcomes and active pipeline; private edits stay outside application/frontend headers. The always-present Loader is a direct member. TransportConfig and BufferingConfig are independent immutable per-instance policies; invalid configuration or a null provider fails before work starts.

`wiola::playback_api` supplies portable state, typed outcomes, snapshots, repeat mode, queue identity and read-only observations. These values can be consumed without the runtime archive. A snapshot owns its resource reference and optional duration; unknown duration differs from known zero. QueueEntry copies own resource/metadata and share only immutable artwork. QueueView is a live read port on the owning control thread: reacquire borrowed spans/pointers after any mutation attempt, including failed reserve. Structural, metadata and selection revisions retain distinct roles.

One control thread issues commands, collects completions and installs prepared resources. Blocking decoder/metadata work runs on owned workers. Output callbacks use bounded Source/Stage operations without allocation, I/O or waiting for control work. Session requires a non-null `core::Lease<audio::Stage>` and retains the supplied processing graph through its outputs. A host composes dependencies with `Lease::dependent`; sharing mutable stages still requires an implementation that supports that concurrency. Prepare may coexist with old callbacks; commit and destruction occur on the control thread after callbacks quiesce.

Opening distinguishes acceptance, successful installation and eventual device-start failure. The kernel prepares processing, output lease, queue/player and owned resource before retiring active playback. Its last fallible step retains the completion; activation/swaps then cannot fail or allocate. A failed candidate preserves the prior pipeline without rewinding its source. OperationError keeps media failure separate from output setup failure, including diagnostics. Outcome batches own their values and report retention overflow.

Admission validates the decoder's own stream/capability contract before preparing processing or output. A valid shape alone does not make a missing exact duration valid. Queue removal cancels only a load for that occurrence; existing playback can remain active after its queue changes. Pause/resume arbitration belongs to the transport state owner rather than a second Session state check.

The selected buffer duration must represent at least one complete frame and a representable PCM capacity for that stream. Positive finite policy values can still round to zero frames or overflow the frame/sample conversion; these report damaged admission before processing, output or queue allocation.

The kernel exposes play/pause/resume, queue operations and occurrence/generation-checked release/restore handoffs. Application toggle policy composes those commands. Changes to intent or position during a handoff remain owned by Session; stale restoration cannot replace a newer occurrence.

Installed media retains its own occurrence and resource identity: a failed candidate or queue removal does not rename the decoder that is still playing. Handoff matches that installed resource, including a decoder retained after its queue entry disappears. It preserves unrelated pending opens; requesting restoration before their completion waits for their outcome. A successful newer install revokes the held ticket; failure allows restoration without moving queue selection. A pending occurrence for the same resource is cancelled, and its new-track intent replaces the old position. Explicit selection while held preserves the latest play intent and revokes the old ticket. The identified load request owns restoration position, so another request cannot inherit a Session shadow position. Non-finite held seeks are ignored and negative seeks clamp to zero.

This primitive quiesces the installed decoder/output pipeline. Exclusion of other provider or metadata I/O during a file transaction belongs to that transaction and its driver; the playback handoff does not claim a global resource lock.

Implementation and focused tests have one owner:

| Mechanism | Code and invariant guide | Tests |
| --- | --- | --- |
| PCM queue and callback source bridges | [buffering](buffering/README.md) | [buffering cases](tests/buffering/README.md) |
| Transport, state and seek protocol | [transport](transport/README.md) | [transport cases](tests/transport/README.md) |
| Decoder request/cancellation lifecycle | [loading](loading/README.md) | [loading cases](tests/loading/README.md) |
| Queue identity, ordering and metadata | [queue](queue/README.md) | [queue cases](tests/queue/README.md) |
| Metadata applicability and bounded work | [metadata](metadata/README.md) | [metadata cases](tests/metadata/README.md) |
| Per-track bundle and reusable output lifetime | [pipeline](pipeline/README.md) | [pipeline cases](tests/pipeline/README.md) |

Configure with `-DWIOLA_COMPONENTS=playback` to build this closure without backend/frontend SDK discovery. Session unit tests supply decoded-stream facts through MediaProvider; real encoded-media journeys belong to codec integration. [Tests](tests/README.md) use ordinary CTest executables.

Clients link `wiola::playback` for the kernel or `wiola::playback_api` for values and contracts. Target dependencies provide the appropriate audio/media/ownership headers and implementation archives. Internal worker headers stay with their owner.

Resources reach Session, loaders, queue entries, snapshots and metadata workers as the same portable `media::ResourceReference`. The kernel preserves namespace/key identity, while queue occurrences retain their own fallback labels. Handoff matches identity even if a label changes; an equal key from a different provider cannot release the installed decoder. The runtime consumer supplies a non-file provider and exercises decoding, rendering, seeking and handoff without a local-file adapter.

`PlaybackSnapshot::identity` identifies the installed occurrence and load generation. Queue
selection can already refer to another entry while a replacement is opening or after that
replacement fails. Replaying the same occurrence installs a new generation. Consumers that
submit delayed operations must capture the installed identity rather than infer it from a
queue index, title or resource path. No identity is reported without a loaded pipeline.
