# Station 07 · The squall

[Open the comparison](index.html) after downloading this directory. Drag the divider or use the arrow keys. Uncheck **Slim visor in second shot** to keep the same gameplay HUD on both sides.

| First Blender study | Storm with the same HUD | Storm with the slim visor |
|---|---|---|
| [![Breakwater](before.png)](before.png) | [![Storm and standard HUD](standard.png)](standard.png) | [![Storm and compact visor](after.png)](after.png) |

These are unretouched 1920 × 1080 frames from CLove on an Apple M4 using OpenGL 4.1 and 4× MSAA. The route fires the Riveter at tick 227. All three shots have identical camera and draw transforms, recoil, health, shields and Porter states. The [first study](../coast/README.md) was recaptured with the updated [radar](../radar/index.html). Only the radar area differs from the original capture.

### What changes in this shot

- The last sunlight outlines a suspended load above the channel. The planet is partly lost behind two layers of cloud. Angled rain and broken water lead into the dark basalt coast.
- The Porters have a recessed scanner, steel shoulder guards and hydraulic arms. An open rear sight keeps the nearer cannon visible. Amber guides along the flooded quay mark the edge of cover.
- The [reflection pass](../../art/coast/storm/mirror.py) traces rays in Blender against the dock and the Porters at their recorded positions. The wet ground stores the result in vertex colors. The rain, sky and reflections are static and specific to this view.
- The [visor](../../art/coast/storm/visor.fh) reads the same combat state as the normal HUD. It covers only the held shot. Menus and prompts remain in the playable build.

The proposal was approved. This page preserves the fixed shot. See [the playable coast](../expedition/README.md) for the island, F7 and F9, the shared visor and new measurements. All game audio remains muted.

### Reproduce

From the repository root with a release build in `build/clove`, Python 3.9+ and Pillow, run

```sh
SDL_AUDIODRIVER=dummy python3 -B art/coast/capture.py --storm --samples 1200
```

[Capture](../../art/coast/capture.py) stages temporary copies of the game. It validates both GLBs at 16 texels per metre, records the three views, checks the camera and every draw, and verifies that the visor changes the vitals while preserving the radar. Results go to `build/storm`. GitHub Actions runs [the short replay](../../tests/run_3d.sh) without profiling and [checks the offline galleries](../../tests/aurelia/check_gallery.js).

To regenerate the GLB and editable scene with Blender 5.3.1, run

```sh
python3 -B art/coast/build.py --storm
```

Use `--blender /path/to/blender` outside the default macOS installation. The builder writes `art/coast/storm/coast.glb` and `build/storm/Squall.blend`. Save hand edits separately. The [generator](../../art/coast/storm/scene.py) is the source for both files. Workbench shows the baked colors. CLove supplies atmospheric lighting, material textures, signal variants and the HUD.

### Frame pacing

Each measured take discards 60 warm-up intervals and excludes the final PNG write. The simulation holds the combat pose. These update-to-update measurements include the frame limiter. The threshold is 16.6 ms (60.2 FPS). Each FPS figure in parentheses is the reciprocal of the adjacent interval.

| Take | Mean | Median | 95th percentile | Longest | At or above threshold |
|---|---:|---:|---:|---:|---:|
| Breakwater · Full geometry | 119.8 FPS | 8.3340 ms (120.0 FPS) | 8.3460 ms (119.8 FPS) | 13.1850 ms (75.8 FPS) | 0 / 1,200 |
| Squall · Full geometry | 103.5 FPS | 9.2345 ms (108.3 FPS) | 12.1474 ms (82.3 FPS) | 20.4430 ms (48.9 FPS) | 7 / 1,200 |
| Breakwater · Trimmed yard | 108.9 FPS | 8.3405 ms (119.9 FPS) | 12.6432 ms (79.1 FPS) | 27.5460 ms (36.3 FPS) | 24 / 1,200 |
| Squall · Trimmed yard | 98.8 FPS | 9.5220 ms (105.0 FPS) | 14.0292 ms (71.3 FPS) | 25.7230 ms (38.9 FPS) | 22 / 1,200 |
| Breakwater · Final | 113.0 FPS | 8.3370 ms (119.9 FPS) | 11.1244 ms (89.9 FPS) | 36.6500 ms (27.3 FPS) | 10 / 1,200 |
| Squall · Final | 98.8 FPS | 9.4120 ms (106.2 FPS) | 13.7772 ms (72.6 FPS) | 35.6600 ms (28.0 FPS) | 23 / 1,200 |
| Breakwater · Final repeat | 112.6 FPS | 8.3380 ms (119.9 FPS) | 11.5245 ms (86.8 FPS) | 21.1960 ms (47.2 FPS) | 8 / 1,200 |
| Squall · Final repeat | 104.6 FPS | 9.1540 ms (109.2 FPS) | 12.1703 ms (82.2 FPS) | 19.5420 ms (51.2 FPS) | 6 / 1,200 |

Each row pair uses the same first study for comparison. The storm export went from 181,274 triangles to 146,020 by [excluding yard triangles outside the fixed camera](../../art/coast/storm/export_view.py) and opening the sight. Reducing the sky grid brought the final count to 129,641 triangles across all variants. The Blender scene keeps the complete yard.

The final repeat reproduced all three PNGs byte for byte without rerunning Blender. Both studies still show occasional long frames. In the two final storm runs, 29 of 2,400 intervals reached the threshold. The longest interval in each run spent most of its time in rendering. The measurements do not establish the underlying cause or guarantee 60 FPS during live gameplay.

[Asset provenance](../../assets/LICENTE.md) · [Production brief](../../BRIEF_AURELIA_V3.md#direcția-artistică)
