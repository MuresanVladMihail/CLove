# FH module boundaries

The active demo entry point remains `../main.fh`. Add mission modules in
`missions/` and decision modules in `ai/` only with the corresponding ticket.
Pass state and functions in, keep all placement in the scene, and test the
same module with a scripted event trace. Never copy a native world into a map.
Use [the contracts](../../../../../docs/CONTRACTS.md) for names and payloads.

A minimal state module for a headless test can follow this shape.

```fh
fn missionState(sceneId) {
    return {"scene":sceneId, "beaconOrder":[]};
}
```
