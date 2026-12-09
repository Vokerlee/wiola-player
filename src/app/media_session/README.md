# Native system media sessions

`wiola::media_session` owns the operating system media-session port, bounded command inbox,
platform factory and drivers. Its public headers use standard C++ types. It depends only on the
foundation FIFO and threading support; it does not depend on Qt, playback, storage or networking.
Configure `-DWIOLA_COMPONENTS=media_session` to develop and test it independently.

The Windows shared library exports only the platform factory. CMake generates its export
declaration for the active toolchain and library kind; implementation helpers and Windows COM
symbols remain private. Public value types and the abstract port are defined in the header.

```mermaid
flowchart LR
    OS[Headphones / OS media controls] --> Driver[Platform session driver]
    Driver --> Inbox[Owned bounded command inbox]
    Frontend[Any frontend adapter] --> Port[SystemMediaSession]
    Port --> Driver
    Inbox --> Frontend
```

A frontend creates a session for its native window and retains the inbox. The window outlives the
session. Platform callbacks retain only the inbox; they never retain a player or toolkit object.
The frontend consumes owned commands on its owner thread and calls `update` with an owned
snapshot of installed playback. Close the inbox before releasing the driver to reject late input.
The frontend owns command routing and player policy; this module owns OS registration/revocation.

Windows uses `ISystemMediaTransportControlsInterop::GetForWindow`. Driver-local ABI declarations
cover the small SDK surface missing from MinGW, following Microsoft's `windows.media.h`. COM
registrations, apartments and strings have scoped ownership. The fallback factory returns no
driver on platforms without an implementation; frontends decide whether to handle focused keys.

The native tests exercise inbox ordering and retirement without a GUI toolkit. Windows CI creates
a real Win32 top-level window and registers/publishes the media session. The standalone consumer
uses only the exported target and public headers, demonstrating that another frontend can
implement the port without importing Qt or private source directories.
