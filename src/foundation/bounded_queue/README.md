# Bounded queue

An owned, fixed-capacity FIFO with no allocation during construction, push, pop, move, clear
or destruction. Elements need not be default constructible; occupied slots alone contain `T`.
`T` must have nonthrowing move construction and destruction. Copying is deliberately absent.

```mermaid
flowchart LR
    Producer[Owned value] --> Admission{Space available?}
    Admission -->|yes: move ownership| Slots[Fixed optional slots]
    Admission -->|no: value unchanged| Producer
    Slots -->|pop: transfer ownership| Consumer[Consumer]
```

This is not a concurrent container. One thread owns it, or its caller supplies synchronization
around a larger transaction. Move leaves the source empty; assigning over a destination retires
its previous values. No borrowed element escapes through the API: pop returns an owned optional.

The local-control broker uses it under its own session mutex. Admission prepares fallible
storage before publication; closing the service can detach queued ownership without allocating
in a destructor. OS media input adapters can use the same primitive with their own lock policy.
