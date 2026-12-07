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
