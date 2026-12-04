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
external edits without writing them back. A scrollable page preserves native control sizes
at large fonts, translation bindings update in place, and the shared theme styles vertical
sliders using its existing palette tokens.
