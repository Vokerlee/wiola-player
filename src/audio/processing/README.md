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
gain, not transition behavior or a bound on arbitrary transient/true peaks. The preamp now sums each section's maximum positive response, accounting for overlap and resonance conservatively.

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
and pole-rounding errors. Input/output PCM remains float. History has two values per channel,
is allocated during stopped stream preparation and survives ordinary processing block boundaries.
Retuning alone does not establish click-free arbitrary changes; transition qualification is a
separate renderer responsibility. Reset clears history when transport establishes a discontinuity.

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
query neither advances filter state nor consumes a publication slot.

The headroom policy is `G_pre = -sum_i max(0, peak_dB(H_i))`. Each section maximum is
computed from its actual coefficients, including shelf/pass-filter resonance. The sum is an
upper bound on the cascade's steady-state logarithmic response; it can attenuate more than a
joint cascade optimum when peaks occur at different frequencies. The displayed preamp makes
that trade-off visible. It is not a transient, sample-peak or reconstructed true-peak guarantee.

For `x = cos(w)`, a real-coefficient numerator has squared magnitude `N(x)=A_n x^2+B_n x+C_n`,
where `A_n=4 b0 b2`, `B_n=2 b1(b0+b2)` and `C_n=(b0-b2)^2+b1^2`. Form `D(x)` in the same
way from `(1,a1,a2)`. The stationary points of `N/D` solve:

```math
(A_n B_d-B_n A_d)x^2 + 2(A_n C_d-C_n A_d)x + (B_n C_d-C_n B_d) = 0.
```

`BiquadCoefficients::peak_db` checks real roots inside `[-1,1]` and both endpoints, then
measures each candidate using the transfer function. Polynomial arithmetic uses long double
and a cancellation-resistant quadratic solution. Identity sections bypass the removable common
factor; non-finite coefficients/undefined endpoints fail. Dense frequency scans independently
check the computed peaks across filter types, gains and Q values.

### Live transitions and discontinuities

`EqualizerProcessor` preallocates two complete filter states and a bounded scratch chunk.
A new generation starts the spare state with cleared histories and crossfades for 10 ms:

```math
t[k] = (k+1)/N,    N = max(1, floor(0.010 F_s))
y[k] = (1-t[k]) y_old[k] + t[k] y_new[k].
```

Weights sum to one; correlated identical signals retain unity gain during the blend. This is
an amplitude-complementary fade, not an equal-power fade that would boost identical signals.
Progress is counted in frames, so arbitrary callback chunking and channel count do not change
its duration. Further edits coalesce until the current fade finishes, avoiding discontinuous
mid-fade replacement. Bypass is a transition to the identity; re-entry starts fresh history.
A transport reset accepts the latest bank and clears both states immediately because the source
itself has established a discontinuity. Ordinary rendering performs no allocation or reclamation.

A crossfade does not establish that every possible high-Q edit is perceptually inaudible; the
new filter has finite settling time. Tests qualify chunk invariance, rapid retargeting, reset,
finite output, and callback allocation behavior; listening and performance qualification also
matter before exposing additional automatic effects.

### Numerical and rendered checks

`audio_biquad_test` compares predictions with settled rendered tones across sample rates,
frequencies, Q and gains. Parametric cases cover every filter kind, shelf endpoints,
Butterworth corners and notch rejection. `audio_equalizer_program_test` checks full validation,
identity/order retention, inactive bands, stream changes and allocation-free growth to capacity.
The standalone consumer verifies the exported C++ target without exposing these private formulas.
