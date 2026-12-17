# Scene and tuning files

Wave 0 will put the authored scene in `scenes/nivel_01.json` and reusable
definitions in `prefabs/`. The current demo reads `../level.fh`, `../terrain.fh`
and `../tuning.fh`. Do not replace these until the comparison harness is ready.

This is the minimal document shape for a loader test. It has no placements.

```json
{
  "version": 1,
  "id": "empty_fixture",
  "terrain": "aurelia.glb",
  "entities": [],
  "triggers": [],
  "paths": [],
  "cover": []
}
```

See [the contracts](../../../../../docs/CONTRACTS.md) for units, identity, validation and serialization.
