# DJ listening tools

This owner contains the separate DJ window and gentle tone faders. The equalizer remains
focused on manual bands, response/spectrum display and comparison. Opening or closing either
window changes no stored or audible setting.

```mermaid
flowchart LR
    Menu[Tools menu / EQ shortcut] --> Panel[DjPanel]
    Panel --> Tone[DjToneControls]
    Tone --> Control[Portable EqualizerControl]
    Control --> History[Existing settings and undo history]
```

Bass, Warmth and Brightness keep the existing EQ program representation and ±6 dB limits.
They add to manual bands and follow the equalizer's on/off state; disabled faders explain
that dependency and offer an explicit return to the equalizer. Their physical definitions
are in the [processing README](../../../../audio/processing/README.md).

A held fader is one edit gesture. Hiding the controls ends that gesture even when the mouse
release arrives elsewhere. Reopening refreshes accepted values; visible windows observe
external edits without writing them back. A single scrollable workspace preserves native control sizes
at large fonts, and translation bindings update in place.

Each tone strip keeps a compact, font-scaled `DecibelFader` and a separate dB readout.
`DecibelFader` only paints: native `QSlider` still owns mouse/keyboard input, accessibility and
edit gesture signals. Its painted handle uses the same style geometry as native hit testing.
The scale marks zero explicitly; accent runs from zero to the current gain, rather than filling
half a rail at the neutral setting. Handles, cards and readouts use the shared theme palette.
Growing the window leaves faders at their natural height; increasing the font enlarges them.

The adjacent filter region contains `DjFilterControls`, backed by the independent application
`SoundToolsControl`. It offers a dynamic de-esser, gentle compression and rumble cut. Each
filter starts off; its strength/frequency controls stay together in a labelled group with
an explanation. Native settings own frequency bounds. Bypassing additional filters retains
their settings; Reset filters turns them off and restores defaults without changing tone
faders, manual EQ bands or saved presets.

De-esser targeting uses a listening slider labelled Lower hiss (SH) / Higher hiss (S).
The Hz value is a readout, not a required numeric entry. Its bounds come from native
`DeEsserSettings`; moving it changes frequency only and leaves strength/enabled state intact.
Existing saved frequencies are retained and live language changes never issue audio commands.
Rumble cutoff keeps a numeric editor; display polling preserves an uncommitted draft.

Readings explicitly describe the last processed audio block. Unsupported de-esser frequencies
show Waiting for suitable audio and retain the authored value for a later stream. The UI
never claims to isolate a singer from a complete mix. The native processing module documents
the gain limits and full-mix behavior.

Display polling updates numeric controls only when accepted settings change, so a frequency
draft survives timer ticks. Commands refresh accepted values after rejection and report
saving failures without pretending the audible state was rolled back. Translation rerenders
labels and percentages without issuing audio commands.

Tone and filters stay visible side by side in ordinary height-for-width layouts. Section headings contain
their reset actions. The de-esser occupies a wide card above the smaller compression and rumble
cards, balancing the filter area against the compact faders. Strength labels/readouts sit above
full-width sliders; the rumble editor retains its natural width. Native checkable `QGroupBox`
cards own toggle hit testing, keyboard input and child enablement. Shared appearance roles keep
surfaces, supporting text and disabled slider colors consistent across all themes.

The initial height follows the workspace's contents rather than a fixed number of text rows.
The footer stays separate from the scrolling controls; an error row occupies space only while
reporting a failure. The whole window scrolls at large fonts or small sizes; there are no tabs or
expanding sections. Opening, closing or resizing the window performs no audio reset.
