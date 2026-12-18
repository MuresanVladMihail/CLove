# Aurelia · Station 07

**Playable prototype · development paused after Wave 1.** Sound is on by default.
The window title shows FPS after the first timer sample. Press **F9** to try
the combat yard, **F8** to edit the island or **Esc** to quit.

| F7 · Terrace | Island · Cartridge delivery | F8 · Route editor |
|---|---|---|
| [![Station terrace at twilight](../../../../docs/expedition/after-0.png)](../../../../docs/expedition/README.md) | [![Technician receives a cartridge](../../../../docs/shift/07-cartridge.jpg)](../../../../docs/shift/README.md) | [![Editing waypoints in the yard](../../../../docs/shift/route-edit.jpg)](../../../../docs/shift/README.md#draw-a-service-route) |

## Build from the CLove root

Use CMake 3.22 or later, a C17 compiler and desktop OpenGL 3.3 core. The 3D module is optional and available in the FH executable. The default build stays 2D.

```sh
cmake -S . -B build -DCLOVE_3D=ON -DUSE_FH=ON -DSTATIC_LIB=OFF -DBUILD_SHARED_LIBS=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build --target clove -j 6
(cd opt/examples/fh/aurelia && ../../../../build/clove)
```

For a standalone macOS app, run `sh tools/package_aurelia.sh` from the repository root. Then double-click `build/Aurelia.app` in Finder. The local bundle is ad-hoc signed. The packaged game mounts the Aurelia folder under Application Support above the signed resources. You can place an edited copy of `data/tuning.json` there and press F5. The CLI uses the project files directly.

To start directly in combat, run the following from the CLove root.

```sh
(cd opt/examples/fh/aurelia && AURELIA_ARENA=1 ../../../../build/clove)
```

## Explore the island

Find the three orange beacons on the shore, inside the hangar and by the tower. Stand within 16 metres, point the scanner at a beacon and click. Connected beacons turn cyan. You can keep exploring once Station 07 comes online.

| Control | Action |
|---|---|
| WASD, Shift | Move, sprint or boost the rover |
| Mouse or arrow keys | Look around |
| Space | Jump |
| Click or F | Scan a beacon, pause a robot for four seconds or push a crate |
| E | Enter a nearby rover or exit on a clear side |
| W/S and A/D | Drive forward or reverse and steer |
| P | Pause, show controls and release the cursor |
| R | Restart the mission |
| F5 | Reload movement, view and HUD settings from [tuning.json](data/tuning.json) |
| F7 | Enter or leave the terrace preview during play |
| F9 | Enter the combat yard or return to the island |
| F8 | Open the scene editor or play from the authored start |
| Esc | Quit, with a warning for unsaved edits |

### Radar and audio

The radar rotates with your heading. The outer N marks north. The cyan
sector indicates the forward view. The center is expanded for nearby
contacts. The inner circle is one quarter of the range, 8 m on the island
or 10 m in the yard. The outer contact ring represents 32 m or 40 m.
Distant island beacons stay on the rim. Red diamonds mark Porters holding
an attack token. A scan can reveal suspicious Porters within range.

Press **F** to hear the scanner on the island. Connecting a beacon plays
a separate confirmation sound. In the yard, listen for weapon fire, shield
impacts and the Porters’ charge warning.

### Play the duel

Press **F9** while playing, outside F7 and F8. Save any outstanding editor
changes first. F9 suspends the island and opens a separate yard with three
Porters. F9 restores the island positions and connected beacons. Dynamic bodies
resume at rest. The arena uses its own authored layout. See the [12 screenshots](../../../../docs/duel/README.md).

| Action | Controls |
|---|---|
| Run, crouch, jump | WASD + Shift, Ctrl, Space |
| Aim, fire | Right mouse, left mouse |
| Riveter | Hold to fire. R reloads from reserve. |
| Arc | Q or mouse wheel switches weapons. Tap and release to fire. Hold for 0.9 seconds for a charged shot. Watch the four heat cells. |
| Scan, take the lift | F shows remaining hull. E rides the yellow lift on the right. |
| Inspect AI, reload AI | F1 displays perception, state, attack token and current target. F5 reloads [porter.fh](scripts/porter.fh). |
| Pause, replay, quit | P pauses. Enter restarts after victory or defeat. Esc quits the game. |

The macOS application also accepts `AURELIA_ARENA=1`.
The yard uses [arena.fh](game/arena/arena.fh) for controls, [arena_effects.fh](game/arena/arena_effects.fh)
for hit feedback and sound, [weapon.fh](game/arena/weapon.fh) for the pose and muzzle, [arena_view.fh](game/arena/arena_view.fh) for rendering and
[arena_hud.fh](game/arena/arena_hud.fh) for combat readouts. [visor.fh](game/ui/visor.fh)
shares the visor across combat, exploration and the rover.

### Service vehicles

From spawn, follow the nearest forklift past the rover. Two machines deliver
cartridges on separate pallets to the west wall. Watch the orange cartridge
move into the technician's claw and then into a cabinet. The light changes
after the contacts are secure. Scan a cabinet to read its status. These two
repairs leave the beacon count unchanged. Stand clear to let a blocked driver
resume, or press R to replay the shift. [Screenshots](../../../../docs/shift/README.md).

In the yard, tracked Porters have a hydraulic grapple and a powered nailer. Their optical bars signal the same combat states as before. The 6×6 hauler has a longer chase camera. Enter and leave with E. Line it up with the bay before driving in. Its wheels spin using actual ground travel.

### Compare the terrace

Press F7 during play. The preview starts at the current beacon count. Tab
switches between the current coast and the archived Wave 0 terrace at the same camera position and beacon count.
Keys 1–4 jump to late afternoon, sunset, dusk and eclipse. The left and right arrows
fade between neighbouring states over 24 seconds. The controls disappear after
three seconds. F7 resumes the game with the same progress and island.

Compare the [playable coast](../../../../docs/expedition/README.md) with the
[Wave 0 gallery](../../../../docs/terrace/index.html). Run `python3 tools/check_art.py`
from the repository root to verify both active libraries and the archive.
Use `python3 tools/profile_aurelia.py --terrace 0` for the animated preview at
1080p. Repeat with 1, 2 and 3 for the other lighting states.

### Edit the scene

Press F8. The rover starts selected. Drag the selected object with the left
button or use the arrow keys to move it in 0.25 m steps. Hold the right
button to look, fly with WASD, and use Q/E to descend or ascend. Shift
speeds up flight. Movement is horizontal. Locked terrain, collisions and
the land boundary restrict placement.

Press Z to undo, Y to redo, and F6 or Cmd/Ctrl+S to save. F8 starts a fresh
playtest and retains your edits and history. Unsaved edits block quit until
you save or explicitly discard with F10. A conflicting external save is
left alone. The editor saves authored positions and routes. Motion during
play stays in the simulation.

In the project, the editor updates [nivel_01.json](data/scenes/nivel_01.json).
The signed Mac app writes a separate copy to
`~/Library/Application Support/Aurelia/data/scenes/nivel_01.json`.
On a Mac keyboard with media controls you may need Fn with the function keys.

### Draw a robot route

1. Press **F8**, select a robot and press **P**. With no worker selected,
   P frames the first forklift. **Tab** cycles through the three machines.
2. Click the ground to add a waypoint after the orange marker. Click **A**
   to insert before the first waypoint. Click **B** to append at the end.
   A and B mark the fixed approaches to the work sites.
3. Drag a numbered point, use arrows to nudge it, or press Backspace or
   Delete to remove it. Z and Y undo and redo. **P** restores the scene camera.
4. Press **F6** to save. **F8** starts the shift with the current edits,
   including unsaved edits. A forklift drives out along the points and
   returns in reverse order. Robot 2 uses its route during panel inspections.
   Pickups, tool work and final alignment remain automatic.

Check the full trip with a loaded skid. The editor checks static corridors
and the driver brakes for people, crates and vehicles. A parked obstruction
can hold up a delivery. See the [route captures](../../../../docs/shift/README.md#draw-a-service-route).

## A minimal 3D scene in FH

[Read the complete example](examples/minimal.fh). To run it without replacing the game, use a separate directory from the CLove root.

```sh
mkdir -p build/aurelia-mini
cp opt/examples/fh/aurelia/examples/minimal.fh build/aurelia-mini/main.fh
(cd opt/examples/fh/aurelia && cp config.fh icon.png models/aurelia.glb ../../../../build/aurelia-mini/)
(cd build/aurelia-mini && ../clove)
```

The example drops a one-metre cube from three metres up. The static box provides a floor. The island mesh supplies the visible surface. Adding a mesh alone does not create collision geometry.

### FH scene API

Units are metres, seconds and radians. Y is up. At zero yaw and pitch, the camera looks along negative Z. Positive yaw turns right. Run the fixed-step simulation in `love_update`, then render in `love_draw`. All functions below are registered in `src/scene3d/scene.c`.

| Call | Result or effect |
|---|---|
| `love.scene.load(file)` | Load a self-contained GLB and create a fresh physics world. Previous body IDs expire. |
| `love.scene.body(kind, x, y, z, hx, hy, hz, yaw)` | Return an integer ID. Supply the centre and half-extents. Kinds are 0 static, 1 player capsule, 2 dynamic cargo, 3 rover and 4 kinematic patrol. For a capsule, hx is the radius and hy is half the total height. |
| `love.scene.position(id)` | Return an array `[x, y, z]` containing the body centre. |
| `love.scene.place(id, x, y, z, yaw, enabled)` | Use 0 to disable the body. Use 1 to enable it, teleport it and zero its velocities. |
| `love.scene.move(id, vx, vz, jump, yaw[, graceSeconds])` | Set horizontal velocity. A positive jump sets vertical speed if grounded or within the optional ledge grace period (0–1 s). Yaw turns rovers and patrols. The player's view turns separately. |
| `love.scene.step()` | Advance Box3D by 1/60 s in four substeps. Accumulate elapsed time as in `minimal.fh`. |
| `love.scene.trace(x, y, z, dx, dy, dz, skip, impulse)` | Cast a segment from the origin along the displacement. Return `[id, fraction]`, or `[0, 1]` on a miss. Skip bits are 1 for static, 2 player, 4 cargo, 8 rover and 16 patrol. Use 0 impulse for a read-only query. A positive impulse pushes hit cargo. |
| `love.scene.capture(enabled)` | Use 1 to capture the mouse or 0 to release it. Screenshot mode keeps it free. |
| `love.scene.mouse()` | Return relative motion `[dx, dy]` since the previous read. |
| `love.scene.begin(x, y, z, yaw, pitch, time)` | Set the camera, clear depth and start the 3D pass. Time drives the ocean texture. |
| `love.scene.lighting(a, b, blend, azimuth, elevation, radius, eclipse[, twilight])` | Set lighting for this pass before drawing. Each palette is an array of four `#RRGGBB` strings ordered by sky top, horizon, light and shadow. Blend and eclipse are fractions in [0, 1]. The sun angles use radians with a radius in [0, 1]. Optional `twilight` holds `[parentAzimuth, parentElevation, parentRadius, grain]` in radians with radius in (0, 1] and grain in [0, 1]. Omit it for the original sky. |
| `love.scene.draw(mesh, x, y, z, yaw, pitch, scale, layer)` | Draw a named GLB mesh. Layers are 0 world, 1 procedural sky, 2 water, 3 first-person overlay and 4 painted sky at the far plane. Draw the overlay last because it clears depth. |
| `love.scene.drawBody(id, mesh)` | Draw the mesh at the body's current position and rotation. |
| `love.scene.finish()` | Restore 2D render state for the HUD. |

### Model instances and Orbit

Scene calls are `love.scene.*`. Create a model once in
`love_load`. Position and scale belong to the instance, mesh data to the scene.
Use a GLB path alone for a single named mesh, or specify both the path and the
mesh name. After loading a library, a bare mesh name selects the primary GLB.
Load another scene to release every library, body and model in the old scene.

```fh
love.scene.load("models/aurelia.glb");
let rover = love.model.new("models/maintenance.glb", "hauler");
rover:setPosition(0, 0.84, 0);
rover:setRotation(0, 0.9, 0);
rover:setScale(1.5);
# Inside love_draw
love.scene.begin(0, 2, 6, 0, 0, 0);
rover:draw();
love.scene.finish();
```

Rotation is pitch, yaw, roll in radians. A native resource uses a colon.
The same call can be written as `love.model.draw(rover)` or
`love.graphics.drawModel(rover)`. [Orbit](../../../packages/orbit/README.md)
uses bound closures. For a mesh in the primary library, use `OrbitModel("station").setScale(1.5)`.
Open [the offline guide](../../../packages/orbit/index.html) for two full examples.
The package link in this directory resolves to the shared source. On filesystems
without symlinks, copy the four FH files from `opt/packages/orbit/` to
`packages/orbit/` and `opt/packages/editor/history.fh` to `packages/editor/`.

## Tests and screenshots

Run this from the example directory, in a desktop session with OpenGL. It runs hidden (`CLOVE_HIDDEN=1`) and silent: nothing appears on screen or takes the focus, and the screenshot is the frame the window would have shown. Replace `all` with `inside`, `drive`, `complete` or `pause` to capture a specific state. Unset AURELIA_TEST, CLOVE_HIDDEN and SDL_AUDIO_DRIVER for interactive play.

```sh
CLOVE_HIDDEN=1 SDL_AUDIO_DRIVER=dummy AURELIA_TEST=all CLOVE_NO_ERROR_SCREEN=1 CLOVE_SCREENSHOT_FRAME=4 CLOVE_SCREENSHOT="$PWD/test.png" ../../../../build/clove
```

The tests position the player at the start of each scenario. They cover jumping, landing, wall collisions, visibility, driving, crate impulses, single beacon activations and restart. They do not measure input latency.

## Project layout

| Location | Contents |
|---|---|
| [game/world](game/world) and [game/ui](game/ui) | Island simulation, service vehicles, terrace preview, visor and radar |
| [game/arena](game/arena) and [scripts](scripts) | Combat controls, rendering and the reloadable Porter controller |
| [game/editor](game/editor) and [data](data/README.md) | Scene editing, routes, authored JSON and live settings |
| [models](models) and [audio](audio) | Ready-to-load GLB libraries and WAV files |
| [Shared packages](../../../packages) | Orbit and the editor’s undo history |
| [Art tools](../../../../art/aurelia) and [Sculta](../../../../art/sculta/README.md) | Asset generation outside the playable folder |

[The staging script](../../../../tools/stage_aurelia.sh) assembles the same runtime files
for packaging, profiling and tests. The [handoff notes](../../../../docs/PROGRES.md)
record the last playable state and work deferred until development resumes.

## Assets and limitations

- [main.fh](main.fh) owns callbacks, [motion.fh](game/world/motion.fh) owns the fixed step and [actions.fh](game/world/actions.fh) handles the rover and scanner.
- [tuning.fh](game/tuning.fh) validates live settings. [level.fh](game/world/level.fh) builds bodies from the [scene and prefabs](data/README.md).
- [display.fh](game/world/display.fh) draws the scene and [hud.fh](game/ui/hud.fh) draws the overlay. [checks.fh](game/checks.fh) replays the mission tests.
- From the repository root, `tools/check.sh` exercises both runtimes. After building the release executable, run `python3 tools/profile_aurelia.py` for a 1080p sample without changing your game files.
- Always use [Sculta](../../../../art/sculta/README.md) for 3D models, including prototypes, revisions and standalone previews. Blender sources are archival.
- To reproduce the archived source geometry, `python3 -B art/expedition/build.py` at the repository root builds both original playable GLBs with Blender and Pillow. Use `--only arena` or `--only aurelia` to rebuild one map. Each validated library replaces its GLB. The editable scenes go to `build/expedition`. The legacy `art/aurelia/generate.py` and `art/aurelia/arena.py` write to `build/legacy-island` and `build/legacy-arena`. The game runs without Blender or Python.
- `aurelia.glb` stores local-space meshes. Moving parts share an origin until FH positions them. Keep mesh names and apply transforms on export. The renderer reads triangles, positions, UVs, vertex colours and embedded base-colour textures. It ignores glTF scene hierarchies and skeletal animations. External textures are unsupported.
- `src/scene3d/render.c` uploads geometry to the GPU. The scene module calls Box3D directly in C. FH receives scene IDs and never handles native pointers.
- The playable surface is flat. Walls, large rocks and the rover have simplified colliders. Plants, distant rocks and the ocean are scenery. The rover has a single rigid body with controlled rotation and no per-wheel suspension. Robots patrol with procedural animation. Lighting is baked into vertex colours.
- The HUD uses Arial Bold on macOS and falls back to CLove's embedded font.

## Credits

CLove and FH by Mureșan Vlad Mihail, muresanvladmihail@gmail.com. This demo extends CLove revision `bec85dd` and uses its bundled FH interpreter.

Box3D by Erin Catto, C sources and headers from [804557e](https://github.com/erincatto/box3d/tree/804557eb957ae77454c33f09b34a23bd4ffb0708). GLB import via cgltf by Johannes Kuhlmann, [85cd623](https://github.com/jkuhlmann/cgltf/tree/85cd62382dfea638278962690cf515023f33ed00). Licences accompany the sources and the macOS bundle.
