# Listening effects

`SoundTools` is a portable `Stage`: no Qt, settings files, decoder or device dependency.
Its owned settings combine three independent operations; EQ bands and tone controls are
outside this module. All operations start disabled. These effects change a finished mix;
a de-esser cannot identify a singer separately from cymbals or other bright instruments.

```mermaid
flowchart LR
    PCM --> Rumble[Rumble high-pass]
    Rumble --> Split[Complementary low/high split]
    Split --> DeEss[High-band attenuation]
    DeEss --> Compressor[Linked gentle compression]
    Compressor --> Output
    Settings[Validated control-thread settings] --> Handoff[LatestBuffer]
    Handoff --> Rumble
    Handoff --> DeEss
    Handoff --> Compressor
```

## Ownership and timing

One control thread publishes complete validated `SoundToolsSettings`; one render thread
acquires the latest value at each block boundary. A separate latest-value handoff carries
owned observations back to the control thread. Preparing a stream allocates per-channel
filter histories into a candidate. Only a stopped-output commit replaces active state;
failed or discarded candidates leave it unchanged. Rendering and reset allocate nothing,
take no locks, perform no I/O and add no queued lookahead or frames.

Settings, enable states and normalized amounts change with a 20 ms one-pole transition.
Bypass finishes that transition and becomes an exact PCM identity. Reset clears histories
and gain envelopes without erasing settings. Process only complete interleaved frames;
an incomplete final frame is untouched. Invalid samples entering active processing become
zero and clear their channel's histories. Double precision intermediate arithmetic and a
finite float-range conversion prevent invalid output from poisoning later stages.

## Complementary crossover and rumble removal

For sample rate $f_s$ and cutoff $f_c$, the bilinear transform of a first-order low-pass gives

$$k=\tan(\pi f_c/f_s),\quad a=(1-k)/(1+k),\quad b=(1-a)/2,$$
$$l[n]=b(x[n]+x[n-1])+a\,l[n-1],\qquad h[n]=x[n]-l[n].$$

Thus $l+h=x$ exactly before rounding. Unlike independent low/high designs, unity recombination
adds no crossover ripple. The low-pass pole interpolates toward the new stable pole; recomputing
$b$ from $a$ preserves DC gain. Each channel has its own histories. All smoothing coefficients
are $\alpha=1-\exp[-1/(\tau f_s)]$, calculated with `expm1` for precision.

Rumble cut removes the low component: $y=x-w\,l$, with smoothed enable $0\le w\le1$.
The retained cutoff is 20–160 Hz, initially 40 Hz. This is a gentle 6 dB/octave high-pass,
not noise cancellation. A cutoff outside the stream's usable range is bypassed, not silently
rewritten. The crossover uses at most $0.4f_s$ internally; effect availability requires
$f_c<0.45f_s$. The original frequency resumes when a suitable stream arrives.

## De-esser

A high-band detector drives attenuation of that band only. This follows the general
[split-band de-essing approach](https://www.mathworks.com/help/audio/ug/SplitBandDeEssing.html),
using a bounded downward gain law rather than a static treble cut.
The cutoff is 2–12 kHz (initially 6 kHz). At every frame, the detector peak is
$p[n]=\max_c|h_c[n]|$. Its envelope follows

$$e[n]=e[n-1]+\alpha\,(p[n]-e[n-1]),$$

with 0.5 ms attack when the peak rises and 60 ms release otherwise. For smoothed strength
$u\in[0,1]$, threshold $T=-12-24u$ dBFS and $L=20\log_{10}\max(e,10^{-20})$,

$$D=\operatorname{clamp}(0.75(L-T),0,9u),\quad g=10^{-D/20},$$
$$y_c=x_c+(g-1)h_c.$$

A single gain for all channels preserves the image of corresponding signal components.
Quiet high frequencies remain unchanged; low frequencies are preserved by the complementary
split. The maximum high-band reduction is 9 dB. Bright drums can trigger this detector too;
this is signal processing, not source separation or speech recognition.

## Gentle compression

The full-band peak uses the same linked envelope equation with 10 ms attack and 120 ms release.
For strength $u$, ratio $R=1+2u$, threshold $T=-12-12u$ dBFS, $z=L-T$ and knee width 6 dB,

$$K(z)=\begin{cases}0&z\le-3\\(z+3)^2/12&-3<z<3\\z&z\ge3,\end{cases}$$
$$D=\min[6,(1-1/R)K(z)],\qquad y_c=x_c\,10^{-D/20}.$$

Reduction is capped at 6 dB with no automatic makeup gain. This narrows loud peaks; it never
raises quiet passages or guarantees that every recording improves. It is not a brick-wall
limiter: attack is finite, and the player's final output protection remains responsible for
its own overload policy. Amount zero and a disabled master return to neutral smoothly.

The frequency limits are named constants on each settings type. The validator and frontend
share those bounds; a view cannot silently diverge from the native parameter contract.
