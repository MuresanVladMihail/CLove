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

## Duel data

F9 loads [scenes/arena.json](scenes/arena.json) independently of the editor.
The seed, start, three homes, lift endpoints and collision boxes are in metres,
with yaw and pitch in radians. New vehicles, machinery and wear are generated
by `python3 -B art/sculta/build.py` from the repository root. The rover
prefab adds 0.51 m to the saved vertical anchor for its new collision centre.
The old terrain libraries stay in place. Both maps use `palette.json` at 16
texels per metre and `sky.json` for rain and lighting. The archive uses
`terrace_palette.json` and `terrace_sky.json`. Run `python3 -B arena_audio.py`
from the game directory to rebuild the mono WAV effects. Both asset sets ship prebuilt.

[combat.json](combat.json) contains health, damage multipliers, perception,
rates and timers. [duel_view.json](duel_view.json) holds first-person offsets,
HUD measurements in the 1280 × 720 reference space and audio keys. Enter the
yard again to load changed data. F5 in the yard reloads only the FH decision
script. A rejected candidate leaves the previous script in place.

### Service shift

[service.json](scenes/service.json) adds work orders to the island. Each driver
and the technician refer to an existing patrol ID. Coordinates use world XYZ
in metres on the fixed yard floor. The first turning point aligns with the
pickup, the last with the receiving mark. The two cabinets face west.
F8 still owns the start positions. Reset builds fresh jobs from those starts.
The editor does not write simulated loads, paths or panel states into the level.

In [tuning.json](tuning.json), F5 can change travel and docking speeds,
turn rate, braking clearance and pulse frequency. Restart when changing
physical dimensions, grip or lift times, or the service plan. Re-enter F9
to rebuild the yard. Returning to the island rebinds the loads to fresh
Box3D handles and keeps each job's progress.
