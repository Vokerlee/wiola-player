# Application playback

PlaybackService owns the portable kernel Session and the built-in equalizer/volume chain used by application commands. Playback policy and presentation stay here; widgets and native device construction belong to their adapters.

```mermaid
flowchart LR
    Frontend[Frontend commands] --> Service[PlaybackService]
    Service --> Kernel[Playback Session]
    Service --> Processing[Owned processing chain]
    Native[Native playlist workflow] --> Queue[PlaybackQueue]
    Queue --> Local[Explicit local resource conversion]
    Queue --> Service
```

Service commands and observations use `media::ResourceReference`. The same reference reaches Session, snapshots and resource handoff without a second path cache or filename interpretation. The caller supplies the media provider and output factory. A new provider can interpret its own keys without changing this service or the kernel.

PlaybackQueue adapts the current path-based library and saved-playlist workflows into those commands. Its explicitly named path operations perform local conversion at this boundary. Saved-playlist destinations and transfers live with [catalog commands](../library/README.md); they do not own the playback queue. Frontend event delivery and persistence completion do not belong to Session.

VolumeControl and EqualizerControl own frontend control policy beside PlaybackService. They apply restored values without writing them back and send semantic writes through PlaybackSettingsWriter. The borrowed playback service and writer outlive the controls. The writer owns persistence failure behavior; a failed write does not roll back a runtime audio change that has already been applied.

PlayerSettings carries typed startup values. QtSettingsAdapter owns every volume/equalizer key and its encoding; controls contain no QString, QSettings or storage keys. Unknown equalizer band indices are ignored before either audio mutation or persistence. Gains for valid layout bands remain available even when a current stream cannot reproduce that band.

QueueSettings owns restoration and capture of the current queue. QueueSettingsStore supplies owned QueueSnapshot values; the host supplies the track availability check. Local resource conversion is explicit here, while QSettings decoding and native existence checks remain outside the policy. Repeat is an engine enum in the snapshot; integer encoding belongs to the store adapter.

Occurrence remapping preserves duplicate paths as separate queue entries. Legacy filename selection is relative to the newly appended portion of the queue. Save omits resources whose provider has no local path, and never invents a local filename for a different provider. The borrowed playback service and snapshot store must outlive the workflow; restore runs during application startup while playback still accepts queue changes.

A rejected restoration admission is counted as unrestored tracks before any occurrence mapping is built. This keeps explicit restore calls safe after playback stops accepting work. Capturing the current queue remains available for the final shutdown save.

`wiola::playback_service` builds the PlaybackService façade and volume/equalizer controls using the portable playback kernel and DSP. Configure `WIOLA_COMPONENTS=playback_service` to develop this API with supplied media/output drivers without preparing Qt, codecs or a device backend. Public includes use `<wiola/app/playback/...>`. Its ordinary target declaration lives here beside the implementation.

`wiola::playback_preferences_api` contains the typed settings writer, queue snapshot store and scale contracts. A storage adapter can link those headers and playback values without linking the playback implementation. These are ordinary CMake targets; no internal package/SDK installation is required.

An output factory is required even when it intentionally returns no device; missing configuration is rejected before playback state is created. Volume changes apply a valid runtime state before storage calls. If disabling boost fails to save, the runtime position/gain already respect the reduced travel.

The portable composition cases in `app_playback_preferences_test` exercise supplied media/output drivers together with the controls and a memory settings writer. They preserve distinct provider namespaces even when opaque keys match, retain owned failure diagnostics after service/provider destruction, and require teardown to cancel and join outstanding provider work. The same executable runs in the isolated `playback_service` component build; its compile guard rejects accidental Qt dependencies.

## Parametric controls and optional spectrum analysis

EqualizerControl applies and persists complete EqualizerProgram values. Startup accepts a
validated stored program before using the legacy enabled/gain inputs. QtSettingsAdapter owns
that migration and versioned encoding; band identities/types, frequency, gain, Q and enabled
state are saved together. Per-band compatibility controls persist the same complete value,
so later edits cannot leave a saved parametric program out of sync. Snapshots returned by the
application are owned values, not references to reconfigurable audio state.

PlaybackService composes transparent capture stages immediately before and after EQ, followed
by user volume and the existing final sanitizer. SpectrumMonitor retains both capture leases,
starts a worker only when subscribed, and joins it before releasing dependencies. Closing or
hiding the optional view stops its worker and sample copying; playback is otherwise independent.
The service destroys the monitor before the Session/output and processing stages.

The analysis worker discovers owned immutable-shape feeds, rejects windows invalidated during
analysis, and replaces owned immutable snapshots. Only control/analysis roles use atomic shared
ownership; rendering uses prepared state directly. Spectrum arithmetic is documented in the
[processing README](../../audio/processing/README.md). Temporal display averaging operates on
squared amplitude: `P_new = a*P_previous + (1-a)*P_measured`, with `a=exp(-dt/0.12)` and `dt`
derived from the number of capture hops and sample rate. Feed/epoch changes clear averaging.
This averaging changes only the display and never applies audio gain.

SpectrumMonitor accepts an owned C++23 move-only analysis operation for backend qualification
or replacement; the default is the portable Hann/FFT analyzer. The operation runs only on its
worker and outlives that thread. Tests use this boundary to pause an actual analysis while its
source is reset, proving that late results are rejected without timing-dependent guesses.
A worker-analysis failure disables capture and publishes a preallocated unavailable status.
A failed thread start restores capture subscription, reports that status and propagates the
startup failure to its control caller. PlaybackService accepts that same optional analysis operation
and converts subscription-start failures into a rejected `set_spectrum_enabled` command (`false`),
so frontends can report failure without an exception escaping their event dispatch. Subscribing
after shutdown is rejected; unsubscribing remains safe. Stop is idempotent and clears the visible
snapshot.

Saved EQ layout settings are portable owned values. `PlaybackService` forwards complete validated
settings and channel response queries; mono/stereo/declared-5.1 selection happens in stopped DSP
stream activation, not through frontend polling. Legacy single-program callers keep their
cross-format behavior until explicit per-layout settings are supplied.

Playback settings carry immutable owned layout snapshots. Restoring prefers the complete layout
collection, then legacy parametric/graphic values. EqualizerControl writes complete collections
so editing one mode cannot discard another. The Qt driver owns the versioned schema; native
control/model code has no JSON or QVariant dependency.

`EqualizerWorkspace` owns A/B slots for each decoded channel mode through immutable shared
programs. A legacy linked preset is copied to every mode on migration; neither slot borrows
mutable editor memory. `EqualizerHistory` stores at most 64 undo steps per mode. A complete
graph gesture is one step, no-op edits preserve redo, and changing one mode never rewrites
another mode's history. History is session state; complete workspace values are persistent.

`EqualizerControl` presents only the selected channel route to the frontend. Unlinking first
clones linked bands to each decoded channel; relinking preserves independent edits. Reset
replaces both comparison slots of the current mode with linked flat bands, remains undoable,
and leaves other modes alone. Each accepted change is recorded before persistence, so even a
failed settings write leaves the audible edit recoverable. A grouped graph edit renders live
and writes once when finished. A/B selects complete authored values; it does not claim measured
loudness matching.

`EqualizerPresets` owns a bounded named library behind `EqualizerPresetStore`. Save, rename
and delete prepare an owned candidate and publish it only after successful storage. Linked
presets can be reused across modes; independent presets declare their audio mode. The library
is independent of the working A/B workspace, reset and undo history. Names are UTF-8 data.

Band audition is a temporary native render program. `EqualizerControl` resolves the selected
band from its current route, builds a bounded frequency window, and never writes it to settings
or history. Channel selection, undo, redo and reset cancel listening immediately; native stream
activation also drops preview before rendering the replacement track. Cancellation is allowed
while shutting down, so releasing a gesture cannot leave a preview latched.

Completing an unchanged gesture performs no settings write and keeps the redo branch intact.
Selecting a band alone therefore cannot migrate preferences or manufacture an undo action.

`ComparisonMonitor` owns an optional worker and a dedicated transparent capture;
it never competes with the spectrum display for its single-consumer feed. The
worker renders A and B against identical fresh source frames, after their peak
protection, and measures three-second K-weighted loudness. It attenuates only:
gᵢ = 10^((min(Lₐ,Lᵦ) − Lᵢ)/20). It does not normalize the song to a target LUFS.
Identical versions and disabled matching require no worker. Immutable curve
snapshots exclude the active-slot selection, so switching A/B reuses measurements.
Changed curves, source epochs or missing capture intervals reset analysis. Stale
results are never applied. All rendering, allocating and loudness analysis here
happen on the worker; the playback callback only publishes preallocated PCM.

The playback processing chain is input meter → comparison capture → spectrum input
capture → EQ/peak protection → smoothed comparison trim → spectrum output capture →
user volume → output meter → final finite/sample clamp. Matching never changes the
user's volume setting. `pump()` applies only current, fresh analysis; `SmoothedGain`
ramps attenuation over 20 ms and returns to unity before a new stream's first sample.
Meters use single control-consumer snapshots, and remain available with the spectrum
window closed. Temporary band audition returns matching trim to unity. Transient
measurements and gain reduction are never persisted or added to undo history.

Spectrum averaging is a worker-side exponential power average with 120 ms time
constant. Its optional switch never changes PCM or matching. A discontinuity
counter accompanies spectrum snapshots so views can clear display-only peak hold
when a stream restarts, including a same-format track replacement or seek.

Volume preservation is enabled by default. Loudness matching is explicitly opt-in:
it deliberately lowers the louder comparison curve and must not silently change
ordinary EQ editing after three seconds. Old settings without this option migrate
to matching off. Enabling it in the listening view starts comparison analysis;
disabling it stops the worker and ramps comparison attenuation back to unity.

The independently retained [sound-tools control](sound_tools/README.md) connects listening
filters and their own persistence port. The processing composition places that stage before
comparison capture and EQ; it does not change the playback kernel or its driver contracts.

### Genre starting curves

`genre_equalizer_presets()` exposes twelve immutable, portable listening curves alongside
(the separately persisted) user preset library. Curves are data in the application layer;
translated names and picker behavior belong to the frontend. Catalog access never writes
settings, installs saved presets or changes defaults. A user can save a modified copy under
any name without modifying the catalog.

Each curve has fifteen editable bell bands, with centers separated by two thirds of an
octave from 25 Hz to approximately 16.13 kHz. The existing `BandLayout` owns their spacing.
For ratio $r=2^{2/3}$, centers and nominal width are:

$$f_i = 25r^i,\qquad i=0,\ldots,14,\qquad Q=\frac{\sqrt r}{r-1}\approx2.145.$$

This Q follows $f_\mathrm{high}/f_\mathrm{low}=r$ and
$Q=f_0/(f_\mathrm{high}-f_\mathrm{low})$. It is a nominal bandwidth specification, not a
brick-wall boundary. The native biquad design accounts for digital frequency warping.
For cascaded bands the response in dB adds: $G(f)=\sum_i20\log_{10}|H_i(f)|$.
Narrower bands and restrained authored gains avoid multiplying a broad boost across many
adjacent controls. Tests sample the combined curves at 44.1, 48 and 96 kHz and bound their
magnitude below 5 dB. Existing automatic headroom and peak protection remain unchanged.
The [processing formulas](../../audio/processing/README.md) define the individual filters.

Approximate centers in Hz, in gain-vector order:

- Low: 25, 39.7, 63.0, 100, 158.7.
- Mid: 252, 400, 635, 1008, 1600.
- High: 2540, 4032, 6400, 10159, 16127.

These preferences are starting points, not universal mastering corrections or automatic
genre detection. Recordings, speakers and taste determine whether a curve helps.

| Genre | Low gains (dB) | Mid gains (dB) | High gains (dB) |
|---|---|---|---|
| Pop | 1, 1.25, 1.5, 1.25, 0.5 | -0.5, -0.5, -0.25, 0, 0.25 | 0.75, 0.75, 0.5, 0.75, 0.5 |
| Rock | 0.5, 1, 1.5, 1.5, 0.75 | -0.5, -0.5, 0, 0.5, 1 | 1.25, 0.75, -0.5, 0.25, 0.25 |
| Metal | 0.25, 0.75, 1.25, 1.25, 0.25 | -0.75, -0.75, -0.25, 0.25, 0.75 | 0.75, 0, -1, -0.25, 0 |
| Hip-hop | 1.5, 2, 2, 1.75, 1 | 0.25, -0.25, -0.25, -0.25, 0 | 0.5, 0.75, 0.25, 0.25, 0 |
| Electronic | 1.25, 1.75, 1.75, 1.25, 0.5 | -0.5, -0.5, -0.5, -0.25, 0 | 0.5, 0.5, 0.5, 1, 0.75 |
| Dance | 1.25, 1.75, 2, 1.75, 0.5 | -0.75, -0.75, -0.5, -0.25, 0.25 | 0.75, 1, 0.75, 0.75, 0.5 |
| Jazz | 0, 0.25, 0.5, 0.5, 0.5 | 0.25, 0, 0, 0, 0.25 | 0.5, 0.25, -0.25, 0.25, 0.25 |
| Classical | 0.25, 0.25, 0.5, 0.25, 0 | 0, 0, 0, 0, 0 | 0, 0.25, 0.25, 0.5, 0.75 |
| Acoustic | 0, 0, 0.25, 0, -0.25 | -0.5, -0.25, 0, 0.25, 0.5 | 0.75, 0.75, 0.25, 0.5, 0.5 |
| R&B / Soul | 0.5, 1, 1.25, 1.25, 1 | 0.5, 0.25, 0.25, 0.5, 0.5 | 0.25, 0, -0.5, -0.25, 0 |
| Reggae | 1, 1.5, 2, 2, 1.5 | 0.75, 0.25, -0.25, -0.5, -0.25 | 0, 0, -0.25, 0.25, 0 |
| Ambient | 0.5, 0.75, 1, 1, 0.75 | 0.5, 0.25, 0, -0.25, -0.25 | -0.5, -0.5, -0.25, 0.5, 0.75 |

Existing working programs and saved user presets are never rewritten to this layout. A user
selects a built-in genre again to load its current fifteen-band version.

Applying a genre replaces only the displayed route's manual bands through `apply_program`;
tone, EQ bypass, other speakers, other audio modes, the other A/B version, loudness options
and additional filters are kept. Normal settings persistence and undo/redo apply. Genre
recognition compares bands only, so adjusting independent tone faders keeps the genre name;
editing a manual band changes the picker to Custom sound. Existing saved presets still load
their complete authored program through their original contract.
