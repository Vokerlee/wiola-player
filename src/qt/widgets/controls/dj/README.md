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
at large fonts, translation bindings update in place, and the shared theme styles vertical
sliders using its existing palette tokens.

The adjacent filter region contains `DjFilterControls`, backed by the independent application
`SoundToolsControl`. It offers a dynamic de-esser, gentle compression and rumble cut. Each
filter starts off; its strength/frequency controls stay together in a labelled group with
an explanation. Native settings own frequency bounds. Bypassing additional filters retains
their settings; Reset filters turns them off and restores defaults without changing tone
faders, manual EQ bands or saved presets.

Readings explicitly describe the last processed audio block. Unsupported de-esser frequencies
show Waiting for suitable audio and retain the authored value for a later stream. The UI
never claims to isolate a singer from a complete mix. The native processing module documents
the gain limits and full-mix behavior.

Display polling updates numeric controls only when accepted settings change, so a frequency
draft survives timer ticks. Commands refresh accepted values after rejection and report
saving failures without pretending the audible state was rolled back. Translation rerenders
labels and percentages without issuing audio commands. Tone and filters stay visible side by side in a resizable splitter. The whole window scrolls
at large fonts or small sizes; there are no tabs or expanding sections. Opening, closing or
resizing the window performs no audio reset.
