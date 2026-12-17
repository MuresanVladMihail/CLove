# Station 07 data

The game and F8 use [nivel_01.json](scenes/nivel_01.json). This document has
58 entries, including 41 static collision boxes that match the original GLB.
IDs are stable even when the list is reordered. Keep the original order when
editing positions so bodies enter Box3D in the same order as the reference.

- [station.json](prefabs/station.json) defines the body type, model, local
  origin, extents and allowed properties of each prefab.
- Positions are metres. Positive Y points up. Identity faces negative Z.
  Quaternions are in XYZW order. This editor supports translations on the
  ground plane. The loader accepts yaw, unit scale and no paths or cover yet.
- Beacon trigger volumes use target-local coordinates. Moving the beacon moves
  its volume. Static boxes stay locked because their geometry is baked.
- [tuning.json](tuning.json) stores movement, interaction, camera and HUD
  values. During play, change rules.walkMps from 5 to 4, save, then press F5.
  Press F5 again after restoring 5. A rejected edit leaves the previous
  settings and mission state intact. The status shows the file and field.
- The editor saves through love.filesystem.saveDocument. A concurrent change
  causes a conflict. Preserve both edits externally before restarting.

See the [technical contracts](../../../../../docs/CONTRACTS.md) for units,
identity, validation and serialization.
