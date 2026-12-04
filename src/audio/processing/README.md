# Audio processing implementation

The equalizer facade owns one stable authored configuration and a replaceable processing state containing `EqualizerParameters` and `EqualizerProcessor`. Parameters copy that small immutable configuration by value, so temporary inputs or later caller mutations cannot invalidate the validated policy. Control-thread parameters own validated gains; `EqualizerPublication` owns the three fixed publication banks and their handoff. The processing-thread processor is a nonmoving sibling that borrows its enclosing Processing object's parameters; that aggregate destroys the processor first. The processor owns filter history and applies one complete bank at a block boundary. Biquads, coefficient calculation and prepared-bank layout remain private here. Authored parametric programs are portable values exported by this component.

```mermaid
flowchart LR
    Control[Control thread] --> Parameters[Validated parameters]
    Parameters --> Banks[EqualizerPublication: writer / exchange / reader slots]
    Banks --> Processor[Processing-thread filter history]
    Processor --> Samples[In-place PCM]
```

Construct and configure outside playback callbacks. Parameter updates prepare a bank without heap allocation; processing adopts a complete bank without reclaiming dynamic objects. Stop output before reconfiguring stream shape or destroying stages. The implementation/configuration remain stable because the equalizer is noncopyable and nonmovable. Stream preparation first allocates and builds an independent state without changing the active one. Commit copies the latest accepted gains/enabled state and swaps ownership without throwing. A preparation borrows its stage, which must outlive it; discarded candidates have no effect. Repeated commit is inert. A failed allocation destroys only the candidate; active banks, filter history, settings and configuration references survive unchanged. Successful configuration starts fresh filter history for the new stream. The retired state stays owned by the preparation until its destruction on the control thread. It is never reclaimed in a callback.

ProcessingChain keeps a fixed sequence of retained stages and a final sanitizer. Volume publishes bounded gain atomically. Relay publishes a borrowed source pointer; callback quiescence establishes when a former source can be released. These mechanisms share the component but retain their distinct lifetime rules.

Private filter/parameter/processor headers are neither installed nor reachable through the public include root. Only the biquad and publication implementation tests add this scoped private include directory. The public API and native library/vendor types do not depend on each other.

`EqualizerPublication` keeps one writer slot, one reader slot and one atomic exchange slot. Publishing replaces/coalesces the pending bank with one exchange. Acquisition checks for a pending update and exchanges at most once; otherwise it retains its current bank. There is no compare-exchange retry loop in either path. Fixed-size trivial bank storage and lock-free index atomics are compile-time invariants. This bounds algorithmic work; OS scheduling and target instruction timing are separate platform concerns.

The reader's bank remains immutable until that reader acquires again. Its next exchange releases the former read slot after the previous block finished using it. The writer acquires a released spare before reusing it; the reader acquires completed publication before reading it. Reconfiguration may transfer the reader role to setup code only after callbacks have stopped. The two roles each have one thread and no reentrant acquisition.

`ProcessingChain` implements the same Stage preparation port. It collects owned child preparations before returning a composite token; construction/child failure releases every candidate. Only commit activates children, after callbacks stop. Volume and output sanitizer are stream-independent and prepare no token. New stages implement this explicit two-phase contract rather than relying on catch-and-reconfigure rollback.

ProcessingChain construction requires non-null stage leases and owns those dependencies directly. Applications do not need an extra retaining factory around the chain. Rendering iterates existing leases by const reference, with no ownership changes or reference-count operations in the callback.

`Equalizer::response_db` is a serialized control-thread query of the steady-state cascade,
including its current preamp and bypass state. It evaluates the same double-precision coefficients
as the renderer, without consuming a published bank or touching filter
history. Frequencies run from DC through Nyquist; invalid domains or undefined sections return
`nullopt`. Inactive high-frequency bands do not contribute. The result describes settled tonal
gain, not transition behavior or a bound on arbitrary transient/true peaks. The preamp bounds the combined response, including overlapping boosts and resonance, without adding unrelated peaks across the whole spectrum.

Prepare/configure through `Stage::prepare(stage_lease, spec)` and `Stage::configure(stage_lease, spec)`. Driver implementations override the private `prepare_change` hook. The facade retains the actual stage and versions each nonempty candidate; preparation destruction retires the driver candidate before its owner. `ready()` preflights the whole chain, and `commit()` rejects stale or already applied candidates without partial application. Candidate builders/activation are serialized control operations and must not invoke callbacks that reenter configuration. Stateless preparation still returns null without a retention wrapper. Rendering keeps its existing direct, allocation-free interface.


## Signal, units and filter mathematics

A PCM stream consists of interleaved channel samples `x_c[n]`. Sampling frequency `F_s` is in
hertz, frequency `f` in hertz, gain `G` in decibels, and quality factor `Q` is dimensionless.
Linear amplitude gain is `g = 10^(G/20)`; power gain is `10^(G/10)`. A 6 dB amplitude increase
is approximately a factor of two, not six. `f = F_s/2` is Nyquist; a filter center must remain
below it. The stream policy currently activates centers up to `highest_band_share * F_s`.
An inactive band remains authored and can return at another sample rate.

### Programs and identities

`EqualizerProgram` owns a bounded array of `EqualizerBand` values and the enabled state.
Each band carries a stable identity, filter kind, frequency, gain, Q and enabled flag. Stable
identity is independent of row order. Validation checks the whole program, including unique
nonzero identities and finite parameter ranges, before replacing anything. Empty programs are
valid identities. `graphic(layout)` constructs the legacy octave layout for settings compatibility.
Only control operations construct coefficients; one complete bank crosses the publication boundary.
The authored/active count includes enabled in-range identity bands. Render banks pack only
shaping sections: zero-gain bells/shelves do no callback work, but retain their authored IDs,
positions and values. The same packed coefficients determine headroom; no second shaping array
or redundant shaping flag is needed.

### Biquad transfer function and recurrence

All six filter types use a second-order section normalized so `a0 = 1`:

```math
H(z) = (b_0 + b_1 z^{-1} + b_2 z^{-2}) / (1 + a_1 z^{-1} + a_2 z^{-2}).
```

`Biquad::process` implements transposed direct form II independently for each channel:

```math
y[n] = b_0 x[n] + s_1[n]
s_1[n+1] = b_1 x[n] - a_1 y[n] + s_2[n]
s_2[n+1] = b_2 x[n] - a_2 y[n].
```

Coefficients and carried state use double precision to reduce low-frequency/high-Q cancellation
and pole-rounding errors. Entry/output PCM remains float; cascade intermediates are double. History retains the two
recursive states and the last two actual input/output samples per channel,
is allocated during stopped stream preparation and survives ordinary processing block boundaries.
Retuning alone does not establish click-free arbitrary changes; transition qualification is a
separate renderer responsibility. Reset clears history when transport establishes a discontinuity.

### Invalid PCM and recursive state

Before a biquad updates its history, clean the current channel's input sample:

```math
x_clean,c[n] = x_c[n]  if x_c[n] is finite,
x_clean,c[n] = 0      otherwise.
```

This applies to NaN and both infinities. Valid filter history continues through the substituted
zero; subsequent finite samples and other channels match a reference with that one input set
to zero. This prevents a single invalid decoded float from permanently poisoning the recursive
state. The final output sanitizer owns full-scale output clamping; input cleaning adds no gain,
clip or cross-channel operation. Tests compare complete output/history against that reference.

### Parameter conversion and coefficients

The following equations follow the [W3C Audio EQ Cookbook](https://www.w3.org/TR/audio-eq-cookbook/).
For center/corner frequency `f0`, define:

```math
w_0 = 2 pi f_0/F_s,    c = cos(w_0),    alpha = sin(w_0)/(2Q),
A = 10^(G/40).
```

Calculate the unnormalized coefficients below, then divide every `b` and `a1,a2` by `a0`.
The leading denominator coefficient becomes one and is not stored.

| Kind | b0 | b1 | b2 | a0 | a1 | a2 |
| --- | --- | --- | --- | --- | --- | --- |
| Bell | `1+alpha*A` | `-2c` | `1-alpha*A` | `1+alpha/A` | `-2c` | `1-alpha/A` |
| Low-pass | `(1-c)/2` | `1-c` | `(1-c)/2` | `1+alpha` | `-2c` | `1-alpha` |
| High-pass | `(1+c)/2` | `-(1+c)` | `(1+c)/2` | `1+alpha` | `-2c` | `1-alpha` |
| Notch | `1` | `-2c` | `1` | `1+alpha` | `-2c` | `1-alpha` |

For shelves, let `u=A+1`, `v=A-1`, `r=2 sqrt(A) alpha`:

| Kind | b0 | b1 | b2 | a0 | a1 | a2 |
| --- | --- | --- | --- | --- | --- | --- |
| Low shelf | `A(u-vc+r)` | `2A(v-uc)` | `A(u-vc-r)` | `u+vc+r` | `-2(v+uc)` | `u+vc-r` |
| High shelf | `A(u+vc+r)` | `-2A(v+uc)` | `A(u+vc-r)` | `u-vc+r` | `2(v-uc)` | `u-vc-r` |

Bell gain reaches `G` at `f0`. Shelves approach `G` on their selected low/high side and 0 dB
on the opposite side. Their corner lies at half the shelf gain in dB. High/low-pass filters
reject one side; a notch rejects a narrow region around its center. Their gain field is not an
amplitude control. A single second-order high/low-pass section has a 12 dB/octave asymptotic
slope; with `Q=1/sqrt(2)` it has the Butterworth -3.0103 dB corner. This implementation does
not yet expose arbitrary cascaded slope selection.

Q governs width/resonance. For a bell, the cookbook relation between digital bandwidth `BW`
in octaves (measured between half-gain points) and Q is:

```math
1/Q = 2 sinh((ln(2)/2) BW w_0/sin(w_0)).
```

Therefore a fixed Q is not a constant octave bandwidth near Nyquist. Shelf Q is used through
`alpha` as above; increasing Q may introduce overshoot and must not be mistaken for a fixed
shelf-slope control. Gain bounds alone do not bound that resonant overshoot.

### Response and current gain policy

At an analysis frequency, evaluate `z^{-1}=exp(-j 2 pi f/F_s)`. Nyquist uses exactly `-1`
to preserve mathematical zeros/poles instead of the tiny floating-point residue of `sin(pi)`.
Section response is `R_i(f)=20 log10(|H_i|)`. A cascade multiplies transfer functions, so:

```math
H_total(f) = g_pre * product_i H_i(f)
R_total(f) = 20 log10(g_pre) + sum_i R_i(f).
```

`response_db` validates DC through Nyquist. An exact response zero is negative infinity dB;
an undefined pole/domain returns `nullopt`. Zero-gain bell/shelf sections contribute identity,
including removable endpoint singularities. Disabled/inactive bands do not contribute. The
query neither advances filter state nor consumes a publication slot. Control owns a separate
compiled bank, rebuilt only for program/spec changes. Validation and publication reuse the
same designed coefficients; response queries reuse that bank rather than redesigning sections
at every frequency. Enabled-state publication reuses the coefficients and headroom. The renderer
still acquires its own immutable copy through the publication channel; no cache aliases its slots.

The headroom policy reserves the maximum positive **combined** response. Summing the global
maximum of every section independently is excessively pessimistic: ten octave bands at +9 dB
would remove 90 dB from the entire track, although their maxima occur at different frequencies.
Before interval subdivision, `cascade_peak_db` removes common numerator/denominator factors,
including reciprocal bell pairs, with an explicit conservative rounding-error budget. For a
candidate `N/g = D + E`, the unit-circle triangle inequality gives:

```math
|N/(gD)| <= 1 + ||E||_1 max |1/D|
Delta_dB = 20 log10(1 + ||E||_1 max |1/D|).
```

The inverse-denominator peak is computed with the same analytic extrema solver. Long-double
residual evaluation includes an arithmetic margin; uncertain matches remain intact. Each removed
factor contributes its outward-rounded `Delta_dB` to the final bound. Matching tolerance alone
never discards a response. This avoids spending the interval budget resolving mutually cancelling
peaks. The reduced factors retain their scalar gains. For a closed interval `I`, use:

```math
S(f) = sum_i R_i(f)
L = max(0, S(f_1), S(f_2), ...)
U(I) = sum_i max_{f in I} R_i(f)
U = max_{I in partition} U(I)
G_pre = -max(0, U).
```

Every section maximum is evaluated over the **same interval**, including negative maxima when
a section attenuates throughout that interval. Thus `S(f) <= U(I)` inside it. Split the interval
with the largest bound in half and sample both new midpoints to improve `L`. Stop when
`U-L <= 0.05 dB`, or when the fixed 128-interval workspace is full. At that work limit, retain
the conservative bound; never substitute an undersampled estimate. Frequency intervals use
Nyquist-normalized hertz `[0,1]`, so the search has no music-range cutoff or sample-rate grid.
Unshaped identity sections are omitted from this headroom calculation.

This policy preserves the gain required for genuinely coincident boosts and resonant shelves
or pass filters. It runs only during control-thread publication, uses fixed stack storage and
performs no callback analysis or allocation. The work limit can leave additional attenuation
in difficult configurations; the preamp readout shows the actual applied value. This remains a
steady-state magnitude budget, not a transient, sample-peak or reconstructed true-peak guarantee.

For `x = cos(w)`, a real-coefficient numerator has squared magnitude `N(x)=A_n x^2+B_n x+C_n`,
where `A_n=4 b0 b2`, `B_n=2 b1(b0+b2)` and `C_n=(b0-b2)^2+b1^2`. Form `D(x)` in the same
way from `(1,a1,a2)`. The stationary points of `N/D` solve:

```math
(A_n B_d-B_n A_d)x^2 + 2(A_n C_d-C_n A_d)x + (B_n C_d-C_n B_d) = 0.
```

`BiquadCoefficients::peak_db` checks real roots inside `[-1,1]` whose frequencies lie in
the requested closed interval, and both interval endpoints, then
measures each candidate using the transfer function. Polynomial arithmetic uses long double
and a cancellation-resistant quadratic solution. Identity sections bypass the removable common
factor; non-finite coefficients/undefined endpoints fail. Dense frequency scans independently
check the computed peaks across filter types, gains and Q values. Regression tests also render
a 1 kHz tone through ten boosted octave bands, retain the full budget for ten coincident
boosts, and scan mixed high-Q cascades at multiple sample rates.

### Cascade working range

Preamp, samples between sections, recursive histories and crossfade scratch use double
precision. Float PCM is converted once on entry and once on exit; narrowing between sections
would erase small preamplified values before later boosts could restore them. This matters when
the device callback enables flush-to-zero/denormals-are-zero.

For supported normal float input, validation bounds the sum of positive section peaks by
`20 log10(min(DBL_MAX/FLT_MAX, FLT_MIN/DBL_MIN)) - 40 dB`. The margin reserves working range;
unrepresentable programs are rejected atomically, including gain-setter changes. This is a
working-range policy, not a transient-peak guarantee. It supports the full default 64-band
policy, including 64 coincident +12 dB bells and resonant pass filters.

### Live transitions and discontinuities

`EqualizerProcessor` preallocates two complete filter states and a bounded scratch chunk.
Identical accepted programs, unchanged enabled values and gains clamped to the current value
do not publish a generation: warmed output remains bit-identical.
A new generation seeds the spare state from actual signal history and crossfades for 10 ms.
Matching stable band identities and kinds retain each section's last two inputs and outputs, scaled
by `g_new/g_old` for a changed preamp. Rebuild coefficient-dependent recursive state as:

```math
s_1 = b_1 x[-1] + b_2 x[-2] - a_1 y[-1] - a_2 y[-2]
s_2 = b_2 x[-1] - a_2 y[-1].
```

Unchanged coefficients copy the carried states directly, even when packing changes a slot.
Reordering reconnects existing section histories by ID. New/replaced sections
start from the upstream signal's previous two outputs, as an identity section becoming a
filter; they never borrow another band's coefficient-dependent state. The raw input's last
two frames are retained even during flat/bypassed rendering, with bounded per-channel work.
The fade is:

```math
t[k] = (k+1)/N,    N = max(1, floor(0.010 F_s))
y[k] = (1-t[k]) y_old[k] + t[k] y_new[k].
```

Weights sum to one; correlated identical signals retain unity gain during the blend. This is
an amplitude-complementary fade, not an equal-power fade that would boost identical signals.
Progress is counted in frames, so arbitrary callback chunking and channel count do not change
its duration. Further edits coalesce until the current fade finishes, avoiding discontinuous
mid-fade replacement. Bypass is a transition to the identity; re-entry is seeded from the current input history.
A transport reset accepts the latest bank and clears both states immediately because the source
itself has established a discontinuity. Ordinary rendering performs no allocation or reclamation.

A crossfade does not establish that every possible high-Q edit is perceptually inaudible; the
new filter has finite settling time. Tests measure the sample error and first-21-ms RMS
continuity of 0.1 dB edits at 31.25/100 Hz and Q1/Q20, as well as chunk invariance, retargeting, reset,
finite output, and callback allocation behavior; listening and performance qualification also
matter before exposing additional automatic effects.

### Numerical and rendered checks

`audio_biquad_test` compares predictions with settled rendered tones across sample rates,
frequencies, Q and gains. Parametric cases cover every filter kind, shelf endpoints,
Butterworth corners and notch rejection. `audio_equalizer_program_test` checks full validation,
identity/order retention, inactive bands, stream changes and allocation-free growth to capacity.
`audio_cascade_peak_test` independently checks constant/delay sections, removable endpoint
factors and nearly cancelling factors whose real peak must survive matching tolerances.
The standalone consumer verifies the exported C++ target without exposing these private formulas.

## Live spectrum capture and measurement

`wiola::audio_analysis` is an independently linkable portable target. `SpectrumCapture` is a
transparent Stage; `SpectrumFeed` owns one stream's bounded windows; `SpectrumAnalyzer` is
worker-owned numerical analysis. None requires Qt, a decoder, inference or a device SDK.
The capture stage does not modify its input samples. Analysis subscription is optional.

```mermaid
flowchart LR
    PCM --> Before[SpectrumCapture before EQ] --> EQ --> After[SpectrumCapture after EQ]
    After --> Volume --> Output
    Before -. copied complete windows .-> Worker[SpectrumAnalyzer worker]
    After -. copied complete windows .-> Worker
    Worker --> Snapshot[Owned spectrum values] --> View[Optional display]
```

### Capture, hop and lifetime

The default window contains `N=8192` frames, with a hop of `N/4=2048` frames. Each capture
owns a circular PCM window and three preallocated snapshot slots. At 48 kHz this spans about
170.7 ms and can publish about every 42.7 ms after the first complete window. At 44.1 kHz,
frequency-bin spacing is about 5.38 Hz; at 48 kHz it is about 5.86 Hz. Window duration and
hop are analysis cadence, not latency inserted into the audible signal.

The producer copies complete interleaved frames and ignores an incomplete trailing frame.
After filling the window, it copies chronological samples to its owned write slot and publishes
with one atomic exchange. The consumer copies its held read slot on its own thread. Slow
consumption coalesces old snapshots; it cannot block the producer or grow memory. Disabled
capture does no sample copying. No FFT, file access, heap operation or shared-pointer ownership
operation runs in `SpectrumCapture::process`.

`LatestBuffer<Value>` owns the common three-slot algorithm used by both EQ parameter banks
and spectrum windows. Exactly one producer and one consumer use a buffer. The exchange
releases the producer's completed writes and acquires the consumer's retired slot; the
consumer's exchange acquires completed writes and releases its previously held read slot.
A reader's slot is immutable until its next acquisition. There is no compare-exchange retry
loop. Atomic index storage is required to be lock-free. Preallocated vectors may be filled in
place by the producer; only the analysis consumer copies/resizes its own destination.

Stream preparation builds an independent feed before activation. Activation occurs with output
quiescent, swaps the render-owned feed and publishes an owned feed handle for worker discovery.
Atomic shared ownership is used only by control/analysis roles, never the render role. Retained
old feeds remain valid until their consumers release them. Reset increments an epoch and clears
partial-window progress; consumers reject published windows from an earlier epoch. A new
subscription starts fresh capture rather than mixing earlier samples with current material.
Subscription state is one lock-free generation/enabled token, so off/on transitions cannot be
lost between callbacks. Control invalidates the atomic epoch immediately; only rendering resets
the ring and records its capture epoch. In-flight windows retain that recorded epoch and are
rejected after invalidation. The next callback observes token/epoch changes and starts a full
fresh window, including when a control invalidation raced its previous reset. Control may retry
an atomic update; the audio callback performs no retry loop, ownership operation or allocation.

### Periodic Hann window and DFT

For channel `c`, multiply one window of PCM by a periodic Hann window:

```math
w[n] = 0.5 - 0.5 cos(2 pi n/N),    n=0,...,N-1
X_c[k] = sum_n x_c[n] w[n] exp(-j 2 pi k n/N)
f_k = k F_s/N.
```

The denominator is `N`, rather than `N-1`: the window is periodic for spectral analysis.
The [SciPy Hann reference](https://docs.scipy.org/doc/scipy/reference/generated/scipy.signal.windows.hann.html)
distinguishes this analysis window from its symmetric filter-design form. The DFT sign and
unnormalized forward convention are the standard definitions described in the
[FFTW reference](https://www.fftw.org/doc/What-FFTW-Really-Computes.html); neither Python nor
FFTW is a runtime dependency here.

The private radix-2 implementation uses a precomputed bit-reversal permutation and roots
`exp(-j 2 pi k/N)`. At each butterfly level, `even+root*odd` and `even-root*odd` combine two
half-transforms. Its work is `O(N log2 N)` with `O(N)` preallocated scratch. Valid plan sizes
are powers of two from 8 through 65536 frames. A plan is reused for every channel/window;
it has one owner and is not reentrant. The narrow analyzer interface can later adopt another
qualified FFT backend without changing capture, playback or views.

### Display normalization and stereo aggregation

The coherent sum of the Hann weights is `W=sum_n w[n]=N/2`. A real-signal display retains
bins `0..N/2`, doubles interior-bin amplitudes and leaves DC/Nyquist amplitudes undoubled:

```math
s_k = 1 for k=0 or k=N/2, otherwise 2
P[k] = (1/C) sum_c |s_k X_c[k]/W|^2
A_dBFS[k] = 10 log10(P[k]).
```

`SpectrumBin::power` is this squared coherent amplitude. It is not a power spectral density
and summing it does not give RMS energy. A full-scale bin-centered sine has 0 dBFS at its
peak bin; amplitude 0.5 gives -6.0206 dBFS. Full-scale DC/Nyquist also calibrate to 0 dBFS.
Hann sidelobes/leakage and off-bin scalloping still exist: a line spectrum is a measurement,
not an exact isolated-note detector or a verdict on recording quality. Noise-bin levels depend
on resolution; do not compare them as density across different FFT sizes without conversion.

Average channel powers, not waveforms: opposite-phase stereo channels retain their spectral
energy. A signal in only one of two channels reads 3.0103 dB below equal-level stereo under
this channel-average convention. Non-finite input samples become zero for measurement and
are counted in `invalid_samples`; the analyzer never rewrites the source PCM. Silent/invalid
bins display a finite floor, default -120 dBFS. Display smoothing must operate on these powers
before converting to dB and is independent of audible equalizer processing.

### Analysis verification

`audio_spectrum_analyzer_test` compares the transform against an independent direct DFT with
known eight-point window weights. It checks DC/Nyquist and sine calibration, distant bins,
anti-phase/one-sided stereo, silence, malformed windows, invalid plans and non-finite samples.
`audio_spectrum_capture_test` verifies chronological overlapping windows across arbitrary
chunk boundaries, epoch/subscription resets, retained feeds after stream changes, callback
allocation rejection, unmodified PCM and untorn slow-consumer stress under TSan. Existing EQ
publication tests also qualify the extracted common handoff.

## Independent channel routes

Authored programs retain a linked route plus independent numbered routes (up to eight decoded
channels, 64 bands per route). Linked and independent modes retain each other's authored values;
only the chosen mode is compiled. IDs are scoped to a route. The fixed storage bound is separate
from the 64-band editor bound and the compiled-section bound. Renderer histories are allocated
for the actual stream during stopped preparation, never while publishing or rendering.

An independent section processes only its selected interleaved channel. For response `R_c(f)`,
the common automatic preamp is `-max(0, max_c max_f R_c(f))`. It is deliberately common: normalizing
each channel separately would erase intended relative gains and alter stereo/surround balance.
History matching includes the route; an old linked section can seed each corresponding cloned
channel section. New sections seed from preceding same-route signal history. Other channels
are neither filtered nor used as recursive history. All changes remain bounded, atomic bank
publications with frame-counted fades. Unknown layouts retain numbered channels.

## Saved channel-layout modes

`EqualizerSettings` retains mono, stereo, declared 5.1 and unknown-layout programs independently.
Stopped stream activation copies all accepted settings and selects the incoming decoded layout
before its first callback. Unknown six-channel data is not guessed to be 5.1. Editing one mode
leaves the others intact. Explicit layout settings enable this behavior; the legacy single-program
API keeps its cross-format behavior until such settings are supplied. Fixed owned storage keeps
activation and publication nonthrowing/allocation-free; no UI polling is needed to correct the
first block. Invalid saved programs are rejected as one value.

Side and rear 5.1 layouts share the saved surround EQ mode, with routes in canonical
front-left/right, center, LFE, surround-left/right order. Speaker presentation/output mapping
retains the declared side versus rear role; channel count alone never invents that distinction.

### Temporary frequency audition

`make_band_audition` derives a listening window from a selected center `f0` and quality `Q`.
Let `B = f0 / Q`. Its edges satisfy `fu - fl = B` and `fl * fu = f0²`:

```
fl = 2 f0² / (hypot(B, 2 f0) + B)
fu = fl + B
Hlisten(z) = Hhighpass(z; fl, 1/sqrt(2)) * Hlowpass(z; fu, 1/sqrt(2))
```

The rationalized root avoids subtractive cancellation. Edges are clipped to 1 Hz and the
configured safe frequency ceiling; an empty/invalid window is rejected. Two Butterworth
sections give second-order skirts without resonant gain. This is a soft frequency window,
not a brick-wall separation or vocal isolator. The listener button uses this raw frequency window on every decoded channel; speaker labels
come from the stream layout.

`EqualizerParameters` keeps a separate temporary render program. Authored layout settings and
A/B values are never replaced by audition. Publication, transitions and shared headroom use
the same validated compiler as normal EQ. Ending preview recompiles the **current** authored
program, never an old snapshot. Any accepted authored edit cancels preview; prepared stream
activation adopts authored settings only. Preview, cancellation and rendering allocate nothing.
The frontend owns the momentary gesture and cancels it on release, focus loss and closing.

Program equality compares flags, count and authored bands only. Unused fixed-capacity slots
are storage, not settings: removing bands and then serializing a preset cannot manufacture an
EQ change or invalidate undo/redo merely because stale tail values were not serialized.

### Transparent level metering

`LevelMeter` observes whole decoded frames without changing samples. It publishes block sample
peak `max(|x|)` and RMS `sqrt(sum(x²)/N)` through the existing single-producer/single-consumer
latest-value handoff. Display levels use `20 log10(amplitude)` dBFS; silence is negative infinity.
Overloads count values outside [-1,1] and non-finite samples. Invalid values contribute silence
to the statistics and are left unchanged for the downstream output policy. These are sample
peaks, not reconstructed true peaks. A one-second peak hold followed by 12 dB/s decay prevents
short peaks disappearing between UI polls. Stream activation/reset clears meters with a new
epoch. The renderer allocates, locks and destroys nothing.

### Level-preserving protection and comparison gain

`PeakGuard` operates on complete double-precision frames before conversion to float. For linked
frame peak `p`, the allowed gain is `a=min(1,0.999/p)` (unity at silence). Its envelope follows
`g[n]=min(a[n], 1-r*(1-g[n-1]))`, with `r=exp(-1/(0.1*sample_rate))`. Attack is immediate and
release is 100 ms. Every channel receives the same gain, preserving spatial balance. This is
zero-lookahead sample-peak protection, not an oversampled true-peak limiter; it adds no frames
or latency. Actual overloaded peaks can reduce other frequencies briefly, unlike a permanent
cut based on the largest theoretical frequency boost. Invalid values become silence.

`SmoothedGain` is a separate attenuation-only stage for measured A/B comparison. Targets are
finite values in [0,1]; rendering moves by at most `1/(0.02*sample_rate)` per frame. Thus a
full-scale gain change takes 20 ms and never raises peaks. A new prepared stream starts at
unity, while a warm reset retains the current track's requested trim. Both primitives allocate
nothing while processing and use no rendering locks.

### Independent simple tone controls

`ToneSettings` owns Bass, Warmth and Brightness (each −6…+6 dB). They compile as
common sections after the manual cascade: a 150 Hz low shelf, a 350 Hz bell and a
4 kHz high shelf, with Q = 1/√2. Their transfer functions multiply the manual
response, so responses in dB add. They never rewrite, renumber or consume manual
bands. A separate identity domain prevents their filter histories colliding with
user band IDs. Zero controls omit the identity sections; frequencies above the
stream's usable range remain saved and resume on a suitable stream. Common tones
apply equally to every channel, including independently edited channel programs.

### Volume preservation and overload protection

`EqualizerSettings::preserve_volume` replaces fixed worst-frequency headroom with
unity preamp followed by `PeakGuard` on the **double precision output**. A narrow
boost no longer turns down unrelated quiet frequencies. The guard observes the
mixed output of both banks during the 10 ms edit crossfade, before conversion to
float; this also protects transition overshoot. Its single linked envelope keeps
channel balance intact. It adds no lookahead latency. The lock-free reduction
reading reports actual sample-peak attenuation in dB. It is not true-peak or
inter-sample protection. See the `PeakGuard` envelope equations. The native legacy
policy remains available with the option off; the player opts into preservation.

### Short-term loudness for comparisons

`LoudnessMeter` measures three seconds of K-weighted channel energy in 30 rolling
100 ms blocks. It is an analysis owner, separate from audio rendering. K weighting
uses the BS.1770 high shelf (f₀ = 1681.974450955533 Hz, G = 3.999843853973347 dB,
Q = 0.7071752369554196) followed by the RLB high pass (f₀ = 38.13547087602444 Hz,
Q = 0.5003270373238773), bilinearly transformed at the decoded sample rate. The
high-pass numerator is (1, −2, 1), without denominator normalization of that numerator.
The implementation follows the design constants also used by libebur128 and
FFmpeg's `ebur128` filter.

For the shelf, let k = tan(π f₀/fₛ), H = 10^(G/20),
V = H^0.4996667741545416 and d = 1 + k/Q + k². The normalized coefficients are:

```text
b₀ = (H + V k/Q + k²)/d
b₁ = 2(k² − H)/d
b₂ = (H − V k/Q + k²)/d
a₁ = 2(k² − 1)/d
a₂ = (1 − k/Q + k²)/d
```

For the RLB high pass use its own f₀ and Q, with h = tan(π f₀/fₛ) and
d = 1 + h/Q + h²: b = (1, −2, 1), a₁ = 2(h² − 1)/d and
a₂ = (1 − h/Q + h²)/d. Both sections use denominator 1 + a₁z⁻¹ + a₂z⁻².
These equations make rate conversion explicit; no coefficients are reused across
sample rates. They implement the frequency weighting before channel energies add.

For weighted mean squares Eᵢ, L = −0.691 + 10 log₁₀(Σ wᵢ Eᵢ) LUFS.
Front/mono weights are 1, surround weights 1.41 and LFE is excluded. Unknown
multichannel mappings, incomplete three-second windows and silence below −70 LUFS
produce no reading. This is **short-term comparison loudness**, not a gated,
integrated EBU R128 programme measurement or loudness normalization of a library.
Reset clears both filters and the energy window. No process-time allocation occurs.
Reference qualification: a 1 kHz, amplitude 0.1 mono sine reads −23.0 LUFS in FFmpeg;
unit tests cover 44.1/48/96 kHz and declared surround channel weighting.

### Band width geometry and isolated response

`EqualizerBand::width_edges` describes the nominal bandwidth B = f₀/Q with geometric
center f₀: fₗ = 2 f₀² / (√(B² + 4 f₀²) + B), fᵤ = fₗ + B.
Dragging an edge inverts this relation: Q = f₀ / |f − f₀²/f|, bounded to 0.1…20.
These edges are nominal width controls, not a claim that every filter has the same
−3 dB boundary. Audition and graph handles share this geometry. The isolated band
response uses the same native coefficients as rendering, excluding other bands,
common tones, preamp, dynamic peak protection and comparison trim.

The comparison consumer queries `LoudnessMeter::supports` before analysis. Unsupported
sample rates or unknown speaker layouts disable matching only for that stream;
the next supported stream can recover without restarting the player or worker.

### Independent listening filters

[Sound tools](sound_tools/README.md) provides a separate prepared stage for split-band
sibilance reduction, gentle compression and rumble removal. That module documents each
transfer/envelope equation, smoothing law, channel-linking rule and real-time ownership
contract. It does not alter or consume equalizer bands.
