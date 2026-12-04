# Sound tools control

This application owner connects independent native listening filters to a persistence port.
It contains no Qt, file keys, decoder or audio-device code.

```mermaid
flowchart LR
    View[DJ controls] --> Control[SoundToolsControl]
    Control --> Stage[Retained SoundTools stage]
    Control --> Store[SoundToolsStore port]
    Driver[QtSoundToolsStore] --> Store
```

The control retains its stage through `core::Lease`; destroying a playback composition cannot
dangle the processor. Its composition-owned store must outlive the control. Startup restores
validated settings without writing them back. Invalid edits change neither audio nor storage.
An accepted audible edit stays accepted if writing throws; views report that persistence failure
and can still reset the stage. Reset bypasses all additional filters and restores their safe
starting values. It does not change manual EQ bands or the separate gentle tone controls.

Playback composition places the stage after input metering and before comparison capture and
EQ. A/B analysis therefore sees the same processed input as both EQ versions. Spectrum plots
remain before/after EQ observations, rather than a claimed transfer function for nonlinear
compression. The native [sound-tools README](../../../audio/processing/sound_tools/README.md)
defines the DSP and real-time handoff contracts.
