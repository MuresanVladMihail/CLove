# Station 07 · The breakwater

[Open the offline comparison](index.html) after downloading this folder.
Drag the divider, use the arrow keys or switch between the two full views.

| Original yard | Industrial study |
| --- | --- |
| [![Original frame](before.png)](before.png) | [![New frame](after.png)](after.png) |

Both PNGs come from CLove on the same Apple M4 at 1920 × 1080 with OpenGL 4.1
and 4× MSAA. The first is byte-identical to [the Wave 1 flank](../duel/flank.png).
The second uses the same camera, HUD and Box3D replay. The Riveter is firing
at tick 227. One round has connected, three Porters remain, and the player
still has full health and shields.

These archived captures predate the radar update. New runs draw the current
radar in both views. [The squall](../storm/README.md) compares this first
study with a darker treatment from the same camera.

The study tests one question. Does the quiet working port still read as a
dangerous place to fight? The loading rails, scratched steel, shock frame,
hydraulic forks, power lines and warm windows show how cargo comes ashore.
The clearing under the planet puts the silhouette of the first Porter against
a light background. The nearest unit's amber sight signals a shot in preparation.

### Scope

This is a fixed view in the engine. The procedural sky, shoreline, baked
lighting, contact shadows, weapon and robot parts cover this view and pose.
The new GLB only includes the variants needed here. It cannot replace the
complete F9 library. The island, F7 and F9 remain playable as before.

### Reproduce

From the repository root with the desktop release build, Python 3.9+
and Pillow, run the following command. No Blender installation is needed
for playback.

```sh
python3 -B art/coast/capture.py --samples 1200
```

The [capture script](../../art/coast/capture.py) stages disposable copies of
the original assets and runs the [flank route](../../tests/aurelia/duel_route.fh).
Only the mesh library and sky profile change between runs. Both camera records,
all mesh names, positions, rotations, scales and draw layers must match. The
script also validates the palette, mipmap sampler and 16 texels per metre on
each triangle. Without `--samples` the script captures four frames per take.
Results go to `build/coast`. GitHub Actions runs the short check in
[the desktop tests](../../tests/run_3d.sh).

To regenerate the GLB and the editable Blender file, use Blender 5.3.1.
The generator defaults to the macOS application path. Pass `--blender` to
choose another binary.

```sh
python3 -B art/coast/build.py
```

The [Blender project](../../art/coast/model.py) creates named parts in
metres, bakes lighting into vertex colors and sets up the camera from the
[recorded draw calls](../../art/coast/data/flank.json). It saves
`build/coast/Breakwater.blend`. Save edits in a separate file before rebuilding.
The Blender workbench uses the base tints and baked colors for inspection.
CLove applies the textures, visor states, atmospheric lighting and HUD.
The GLB writer consumes the procedural mesh data. Hand edits to the saved
Blender file do not feed back into the generator.

### Frame pacing

Each take excludes the first 60 intervals and the final PNG write. Times are
update-to-update intervals including the limiter while drawing the same pose.
The reciprocal FPS beside each duration describes that specific interval.
These figures cover rendering a held frame, without advancing combat.

| Final GLB | Intervals | Mean throughput | Median | 95th percentile | Longest |
|---|---:|---:|---:|---:|---:|
| Original | 1,200 | 120.0 FPS | 8.334 ms (120.0 FPS) | 8.350 ms (119.8 FPS) | 11.255 ms (88.8 FPS) |
| Study | 1,200 | 120.0 FPS | 8.334 ms (120.0 FPS) | 8.337 ms (119.9 FPS) | 8.390 ms (119.2 FPS) |
| Original, repeat | 1,800 | 120.0 FPS | 8.334 ms (120.0 FPS) | 8.344 ms (119.8 FPS) | 11.690 ms (85.5 FPS) |
| Study, rebuilt | 1,800 | 120.0 FPS | 8.334 ms (120.0 FPS) | 8.344 ms (119.8 FPS) | 8.972 ms (111.5 FPS) |

The first higher-density study reached 33.294 ms (30.0 FPS) for one interval
and averaged 118.3 FPS. The final sky and surface detailing reduced the file
from 135,599 to 112,989 triangles across all variants. Neither final take
reached 16.6 ms (60.2 FPS). The cause of the earlier spike remains unconfirmed.
Regeneration produced the same GLB and the same PNG byte for byte.

[Asset provenance](../../assets/LICENTE.md) · [Production brief](../../BRIEF_AURELIA_V3.md#direcția-artistică)
