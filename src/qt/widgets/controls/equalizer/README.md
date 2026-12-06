# Parametric equalizer views

This module owns the Qt equalizer interface. `EqualizerPanel` adapts application commands and
owned observations; `EqualizerBandEditor` edits one band value precisely; `EqualizerGraph`
paints values and emits editing intents. The latter two have no playback-service, settings-key,
coefficient or filter-history dependency. Audio/filter/FFT equations and render ownership are
in the [processing README](../../../../audio/processing/README.md). Persistence and analysis-worker
policy belong to [application playback](../../../../app/playback/README.md).

```mermaid
flowchart LR
    Graph[Response graph: value input / edit intents] --> Panel[Panel coordinator]
    Editor[Band editor: value input / edit intents] --> Panel
    Panel --> Control[Portable EqualizerControl]
    Control --> Program[Validated complete program]
    Control --> Response[Settled response values]
    Control --> Spectra[Owned before/after spectrum snapshots]
    Response --> Graph
    Spectra --> Graph
```

## Coordinates, units and meaning

The displayed music range is 20 Hz through 20 kHz. Frequency is logarithmic:

```math
u = ln(f/f_min) / ln(f_max/f_min)
x = x_left + u * width
f = f_min * (f_max/f_min)^u.
```

EQ response uses the left dB scale, centered on zero. With visible half-range `R`,
`y = y_center - (G/R)*height/2`. The current range includes the configured band-gain bounds.
Dragging converts coordinates back to hertz and decibels and clamps authored gain to its domain
policy. Numeric editing can retain frequencies outside the displayed viewport. A band outside
its stream's processing range stays authored and is marked inactive; it is not deleted.

The response line includes the current automatic preamp. Handles represent authored band gain
before that preamp, and pass/notch handles sit at zero because those filters have no gain control.
Overlapping filters mean handles are not interpolation points on the total curve. The preamp
readout and status explain this distinction. The line describes the settled target response,
not a measurement of the brief crossfade between programs.

Spectra use the separate right dBFS amplitude scale, from -120 through 0 dBFS:
`y = y_bottom - clamp((A_dBFS+120)/120,0,1)*height`. Gray is before EQ; the accent color is after
EQ, both before user volume. The processing README specifies Hann coherent-amplitude calibration
and channel-power averaging. Response and spectrum values have different references and must not
be added or fitted together just because they share a plot. Their labels/scales remain separate.

Sampling the response adds frequency points near each authored band to the log-frequency grid,
so narrow curves receive additional detail. Coincident sample frequencies are deduplicated
before querying the response. Painting only consumes cached values; it does not
query the audio engine or calculate filters. Themes use the widget palette for the background,
curve, spectrum and enabled/disabled handles. The frequency axis retains its physical ascending
order in RTL locales; translated controls follow the application's layout direction.

## Editing and view lifetime

A click selects without changing a band's values. Dragging changes frequency and, where
applicable, gain. The wheel changes Q multiplicatively; arrow keys adjust frequency/gain or Q,
and Delete removes the selected band. Double-clicking empty plot space adds a bell. The list and
numeric form provide the same operations with ordinary keyboard-accessible Qt controls.

The editor emits only the field that changed in a copied band value. Other fields retain their
full authored precision, even when a spinbox displays fewer decimals. Signal blockers separate
presentation synchronization from user edits. Stable IDs preserve selection independently of row
order. Invalid/stale intents are rejected, and refused edits restore accepted values.

The panel retains no callback-facing state. It polls owned snapshots on the GUI thread, subscribes
only while visible/requested, and unsubscribes when hidden/destroyed. Freeze pins the display,
while playback, analysis and editing continue; it changes no DSP parameters. An unfrozen spectrum
clears after `max(250 ms, 3 * hop_duration + 2 * GUI_refresh_interval)` without fresh
measurements. The hop duration comes from the current stream sample rate and capture hop;
8 kHz audio needs 256 ms per hop before worker/GUI scheduling. The timeout remains bounded
for paused/stopped audio and is recalculated when the stream changes. Disabling live capture or hiding clears both the snapshot and freeze state; reopening or
re-enabling starts fresh display state. A cleared view cannot remain frozen.

Resizable splitters place graph/meters beside the band workspace. The numeric form wraps rows;
its fields stay together without an inner scrollbar. The band list can grow when its divider is
moved, but starts compactly so it does not push numeric controls out of view. A single window-level
scroll area preserves font-derived minimum sizes on small displays. Translation bindings update labels and filter names without replacing
the widgets or resetting numeric drafts. Adding a native filter or another frontend does not
require editing this module's rendering or the playback kernel.

`EqualizerSessionTools` contains recovery, A/B and optional channel controls. The normal view
shows Undo, Redo, Reset EQ, A/B and speaker controls directly. Detected
speaker names describe the decoded track, not an assumed output device. Reset restores both
comparison versions of the current mode to linked flat bands, and Undo recovers them. A/B
compares the two saved settings without claiming measured loudness matching. Graph gestures
emit explicit begin/end events so a drag is one undo step and one settings write. Saving
failures are shown without discarding the audible edit or its recovery history.

`EqualizerPresetBrowser` keeps the ordinary picker short: choose a sound, Save as, or open
Saved presets. Naming, copying with another name, renaming, deletion and file exchange live
in one ordinary reusable library dialog. Closing the EQ window also hides that dialog. Presets save the complete active A/B version, including retained channel routes,
not only the visible speaker. Loading is undoable. Unsupported layouts and invalid names
leave the current sound and existing named presets intact.

Import adds a validated preset to the named library without changing the current sound.
Export writes an owned snapshot of the selected saved preset, so dialog event processing
cannot invalidate the value. Both operations are under Saved presets; failed/cancelled file
operations preserve playback and existing presets.

Hold to listen temporarily isolates the selected frequency region on all decoded channels;
it never changes saved settings, A/B values, named presets or history. Release returns to the
latest authored EQ. Mouse leave, focus loss, window deactivation, hiding, destruction, reset,
channel selection and stream replacement all end audition. Unsupported/disabled bands cannot
start listening. The button also supports holding Space and displays an explicit temporary
listening status. The native processing README defines the window's physical response.

The separate [DJ window](../dj/README.md) owns Bass/Warmth/Brightness faders.
The EQ listening details contain input/output peak/RMS meters, clipping warnings, actual
peak-protection reduction and loudness matching. Manual bands, comparison, channels and
monitoring remain visible together; changing window geometry never changes audio. Reset tone affects only the three gentle
controls and is undoable. Comparison waits for measured audio and never boosts volume.
Meters and loudness matching are independent of live spectrum subscription/freeze.

The solid graph curve is the combined steady response including comparison trim;
the dashed curve is only the selected manual band. Side handles edit nominal band
width for bell/notch filters. Reset selected band returns it to a flat bell at the
same frequency and keeps other bands; Undo recovers it. Visible checkboxes control
averaging (120 ms power smoothing) and optional peak hold, both display-only. Hold
clears on source discontinuities, subscription changes and track changes. No DSP
filter design or loudness calculation lives in these widgets.

Match A/B volume starts off so ordinary EQ edits do not acquire a delayed loudness
trim. Users enable it when comparing two versions; its checked state is saved.

The workspace has no expanding subpanels or spectrum-options menu. Graph, spectrum controls
and meters occupy one region; band editing, comparison and channels occupy the other. The
separate DJ window remains directly reachable. Meter readouts reserve space for changing peak/RMS
text so ordinary audio updates do not resize a frozen response graph. Clear clipping warnings only
acknowledges UI warning counters; it never resets processing, reduces gain or repairs audio.

Manual band commands start from the latest accepted program, so editing a band immediately
after a DJ fader cannot overwrite a tone change that has not yet reached the display poll.
Undo/Redo availability refreshes independently of program equality: an external edit followed
by a reset can return to the same program while still adding recoverable history.

The saved-preset manager presents its own library selection, independently of the audible
picker selection. Selecting, renaming, deleting or reordering a saved entry never loads its
sound. The list supports drag ordering and explicit Move up/down buttons; the picker offers
move/delete shortcuts on saved entries only. Genre curves have no user-library identity and
cannot be deleted accidentally. Export snapshots the manager selection.

Library order is the vector order owned by `EqualizerPresets` and persisted by its existing
store. Reordering commits a proposed copy; failure keeps the accepted order and rebuilds the
list/picker from it. A drag persists the accepted order in the same GUI command; a queued, receiver-bound
callback reconciles the list only after the native view finishes its drop. The manager preserves names and selection across live
translation and refresh without manufacturing audio commands.

The band list has visual priority over occasional commands. Its font-scaled minimum shows
roughly ten lines; the resizable list pane receives most extra sidebar height. Add/remove
live as compact labelled-accessible plus/minus controls in the list heading. Reset and hold
audition share a quiet, natural-width row below it. The shared appearance layer owns their
hover, focus, disabled and pressed contrast. No command, shortcut or audition-release contract
changes when this layout is resized or translated.

Plot drawing takes one text-derived rectangle per layer/operation and reuses it for every
sample. It does not cache geometry across events, so resizing, font and language changes
remain immediate. Existing coordinate conversion serves mouse/keyboard input; painting
passes its already computed rectangle to the same transform. Band loops use the band value
already in hand instead of searching for its identity again. Response sampling uses a
logarithmic frequency grid directly, independently of pixel geometry. No DSP or control-state
contract changes for these rendering optimizations. The native rendering benchmark includes
two synthetic 2049-bin spectra to measure drawing separately from FFT/audio work.
