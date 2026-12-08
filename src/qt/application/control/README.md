# External desktop controls

This adapter maps operating system media buttons to the existing `PlayerControl` facade.
It contains no queue, decoding or playback policy. The facade and audio engine stay independent
of the desktop toolkit and the operating system API.

```mermaid
flowchart LR
    OS[Headphones / OS media session] --> Driver[SystemMediaSession]
    Driver --> Inbox[Bounded owned command inbox]
    Keys[Foreground Qt media keys] --> Inbox
    Inbox --> Poll[Desktop owner-thread poll]
    Poll --> Control[PlayerControl]
    Control --> Snapshot[Installed playback snapshot]
    Snapshot --> Driver
```

Windows uses `ISystemMediaTransportControlsInterop::GetForWindow`, including background media
keys and the system play/pause/next/previous controls. Driver-local ABI declarations cover the
small SDK surface needed by MinGW, following Microsoft's `windows.media.h`; they contain no
player policy. COM registrations and strings have scoped ownership. Event callbacks retain only
the inbox. Close rejects late callbacks, revokes registration and disables the media session.

The host creates this adapter after showing its top-level window and polls it from the existing
player pump. Each poll handles at most eight commands. State and title come from installed
playback, independently of selection in the track inspector. Platform errors disable only this
optional adapter, leaving playback running.

Foreground Qt media keys provide a fallback on systems without an active driver. While Windows
owns an active media session, the Qt filter leaves routing to the OS to avoid duplicate skips.
Auto-repeat is ignored. No global keyboard hook captures keys intended for other applications.
Linux/macOS background media-session drivers are not provided here yet; foreground media keys
work through the fallback. Platform adapters implement one small interface when added.
