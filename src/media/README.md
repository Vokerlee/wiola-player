# Media

This component owns resource access, metadata and artwork values, byte-stream and decoder ports, cooperative operation context, typed results, and the PCM stream vocabulary those ports exchange. Related declarations share one component rather than separate targets for every value type. Link `wiola::media` and include headers from `<wiola/media/...>`. The sole nonstandard dependency is `wiola::quantities`.

```mermaid
flowchart LR
    Consumer[Playback or analysis consumer] --> Media[Public media contracts]
    Provider[Concrete provider] --> Media
    Decoder[Concrete decoder] --> Media
    Stream[Concrete byte stream] --> Media
    Media --> Quantities[Time and frequency quantities]
    Media --> Validation[Shared stream admission and decoder validation]
```

The root headers declare the portable contracts. `audio_decoder.cpp` implements decoder validation beside its declaration; `byte_stream.cpp` owns byte-operation admission beside its port. `tests` contains the deterministic stream, decoder, ownership, metadata and PCM suites. The public target depends only on quantities; native filesystem, FFmpeg, device, registry and GUI implementations remain separate. The [local](local) and [codecs](codecs) subfolders own concrete adapters and their tests; standalone media builds select only the portable target.

ByteStream callers use nonvirtual `read`, `seek` and `tell`. Drivers override the protected `read_impl`, `seek_impl` and `tell_impl` hooks. The public operations reject an already stopped/expired context before backend work and forward that same context for continued cooperation. A zero-length read succeeds without invoking a backend; a nonempty read can report short EOF, but never more bytes than its span. Backend failures remain typed, including unsupported movement or unknown position, and unexpected exceptions retain the caller's existing policy. A failed seek must preserve the backend cursor. Current FFmpeg input requires size-discoverable seekable bytes; signature reading can use forward-only input. No transport scheme or filename dispatch belongs to this port.

Implement a decoder by deriving from `AudioDecoder` and supplying stream information, `decode` and `seek_frame`. Shared validation owns whole-frame alignment, exact-length bounds, decoded position, explicit exhaustion and typed failure propagation. A short read is progress rather than implicit EOF. A nonempty successful read advances or reports EOF. A zero-capacity read/render request does not call the backend or move position; it reports EOF only when the stream is already known to be at its end. Estimated and unknown lengths do not clamp reads. A failed seek leaves the contract's position and exhaustion state unchanged; implementations must make their backend seek transactional and report the achieved position. An exact seek outcome must achieve its target, and every achieved position must respect an exact stream length. Approximate seeks may report a different position within those bounds; estimated and unknown duration hints do not bound seeks.

The caller owns and serializes blocking decoder operations on a worker. Stream information is immutable after construction, enforced by its const storage. Shared read/seek validation rejects an invalid numeric stream specification or a missing exact-length value with a typed damaged-media error before frame arithmetic or backend calls. Valid empty exact streams and unbounded estimated/unknown streams retain their behavior. No scheduler, thread, device callback or backend selection is provided here. `DecoderOpenResult` transfers decoder ownership on success. An asset need not outlive the decoder it creates. `OperationContext` carries cooperative cancellation and a steady-clock deadline; providers and streams choose where to check it. Provider identification accepts an owned ResourceReference; opening an asset does not itself create playback/output state.

`DecoderStreamInfo::validate` owns those stream-fact invariants. A consumer can validate admission before preparing playback resources; read and seek use the same operation before backend calls. Validation reads immutable facts without probing or advancing the decoder, and returns the same typed diagnostic at either boundary.

Configure with `-DWIOLA_COMPONENTS=media` to omit unrelated adapters. Link `wiola::media` directly. Its C++ consumer and unit tests use that target and the selected build controls, without an install/export step.

Concrete driver integration tests live with their implementations. Media contract clients link the owned public target directly.

Use an instrumented build and the standard LLVM reports to inspect this component's coverage. For a focused local report, run `python3 -m scripts.coverage --build-dir BUILD --source src/media --exclude '/tests/|/local/|/codecs/' --target media_audio_decoder_contract_test media_audio_decoder_port_test`. This runs the selected configured tests and reports their mappings; it does not define source ownership, architecture rules or coverage thresholds. CI controls coverage acceptance.


Local file access belongs to [local](local); format recognition and FFmpeg belong to [codecs](codecs). These implementations share the media owner with its contracts. The portable target configures independently of those SDK adapters. Source headers sit with their implementation, while CMake preserves the supported `wiola/media/...` include names.

`ResourceReference` owns a provider namespace, opaque key and display label. Namespace/key determine identity and ordering; labels are per-occurrence display hints. Playback and metadata grouping never parse a key as a filename or URI. A provider interprets only references in its supported namespace. The empty default value describes no installed resource; validity of a provider-specific key belongs to that provider. Implementing another provider requires no new Session method or source-specific kernel branch.

Native path composition and reversal live in [the local adapter](local/README.md). Metadata staging artifacts still describe the existing local file-write transaction; generic playback identity does not grant a resource native write capabilities.

Backend policy requires an explicit `MediaBackendRegistry` backend set; an empty set supports no formats. The registry does not select or link FFmpeg. The host selects `codec::ffmpeg::make_provider()` for the current local-file composition; FFmpeg tests can select `make_registry()` explicitly. Adding another backend changes its implementation and the host composition, rather than a default inside selection policy.

FFmpeg owns its custom I/O context and buffer until after the format context closes. Its C callbacks preserve the first byte-stream failure. Exception translation uses an empty, allocation-free diagnostic so even persistent allocation failure cannot escape a `noexcept` C callback; normal returned errors retain their supplied details.

Channel presentation uses `channel_role(StreamSpec, index)`: mono/stereo can be inferred from
those unambiguous channel counts, while surround speaker names require the declared layout.
The canonical 5.1 side order is front left/right, center, LFE, side left/right. Unknown or
inconsistent multichannel metadata remains numbered; output-device downmix does not rename
the decoded track's channels. Labels/localization belong to each frontend.

Both declared side-surround and rear-surround 5.1 layouts retain their physical speaker roles.
The latter uses back-left/back-right instead of side-left/side-right; unknown six-channel audio
is still never guessed to be either layout.
