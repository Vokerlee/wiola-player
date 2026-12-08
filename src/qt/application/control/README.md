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

## Optional local connection host

`LocalControlHost` owns the desktop discovery file and `PlayerEndpoint` lifetime. It is dormant
unless `--control FILE` is supplied. The file contains the actual ephemeral URL, protocol version
and bearer token; `--control-origin ORIGIN` permits an exact browser origin when needed. This
small discovery format is a public client contract, not an internal settings inventory.

A lock prevents another live instance from replacing the descriptor. Publishing uses QSaveFile
with direct-write fallback disabled, and owner read/write permissions. Windows inherits ACLs
from the selected directory; QFile permissions do not claim to install a private NTFS ACL.
Choose a directory private to the user. Stop removes only the bytes this host published, leaves
a file that was manually replaced and releases its lock. A stale descriptor from an interrupted
process can be replaced after acquiring the lock for the next service.

The host polls after native synchronization and closes before required shutdown writes. Its
shared private lifetime survives a native callback retiring the desktop composition. Exceptions
retire the optional service and its descriptor without stopping playback. Builds configured with
`WIOLA_BUILD_REMOTE_CONTROL=OFF` retain the same desktop configuration ABI and report the optional
service as unavailable without linking Boost or the networking implementation.
