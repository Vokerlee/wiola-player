# Player control

Portable listener commands and application outcomes live here. The current contract separates
rejection from completed effects and persistence: an audible change whose settings could not
be saved is an effect with failed durability, not an unchanged/rejected command. Loading is
asynchronous and retains the playback owner's separate receipt/outcome contract.

```mermaid
flowchart LR
    Client[GUI or native client] --> Contract[Typed intent and result]
    Contract --> Owner[Existing application workflow]
    Owner --> Result[Effect and persistence facts]
    Result --> Client
```

`wiola::player_control` supplies the qualified headers. The ordinary consumer builds without
Qt, concrete media/device backends, AI or networking libraries. The component adds operations
as their actual application handlers are implemented; it does not enumerate widgets or
advertise unimplemented capabilities. Detailed DSP editing remains with its existing owner.

The discriminated result uses `std::variant` so the supported Clang/libstdc++ and Windows
toolchains expose the same contract without another expected-compatibility library.

`PlayerControl` is a nonmoving member of the application's preferences aggregate. Its
playback/volume collaborators are structurally owned by that runtime and outlive it. This is
an explicit short-call borrowing contract, not independent shared ownership. Clients that
outlive a view retain `handle()`; acquiring it on its owner thread returns null after facade
retirement. It must not be dereferenced on a worker or across a reentrant callback.

`state()` copies current facts from the same existing playback/volume controls and exposes
queue occurrence separately from the playback snapshot. It performs no pump, settings write
or mutation. Admission is read from the playback service, not mirrored in a second flag.
