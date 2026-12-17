# Station 07 · Playable coast

The [second study](../storm/README.md) and its slim visor were approved for both playable maps. The current build adds a low sun, a giant planet visible through the cloud layer, static grain in the midtones and new [Sculta machinery](../../art/sculta/README.md). These are CLove screenshots captured on an M4. Press F9 to enter the combat yard. The game still starts with all audio muted.

| On foot | Driving | Inside the hangar |
|---|---|---|
| [![Station approach](all.png)](all.png) | [![Rover](drive.png)](drive.png) | [![Hangar](inside.png)](inside.png) |

[![Beach flank, tick 227](flank.png)](flank.png)

| Charge the Arc | Scan a Porter | Take the lift |
|---|---|---|
| [![Arc](arc.png)](arc.png) | [![Scanner](scan.png)](scan.png) | [![Upper deck](terrace.png)](terrace.png) |

The [shared visor](../../opt/examples/fh/aurelia/game/ui/visor.fh) presents scanner charge on foot, speed in the rover and combat feedback in the yard. The [yard HUD](../../opt/examples/fh/aurelia/game/arena/arena_hud.fh) responds to damage, heat, reloads, hits and the lift. The radar still uses the original detection rules.

| Armoured cab | Freight shuttle | Grapple and driver |
|---|---|---|
| [![Hauler](tractor.png)](tractor.png) | [![Pallet](loads.png)](loads.png) | [![Loader](claw.png)](claw.png) |

The hauler’s Box3D volume is 3.00 × 2.70 × 6.08 m. The floor stays aligned with the previous document using a vertical origin offset. These captures predate [the maintenance shift](../shift/README.md). The current freight case travels on a separate Box3D skid and its cartridge transfers to a technician. The Porter chassis follows travel while its working head tracks the player. The existing hit volumes approximate the bodies and omit the tips of the moving tools.

## Terrace

F7 pauses play. Tab switches between the archived V0-07 view and the current coast. The same camera, beacon count and authored rover placement are used. Keys 1–4 select a phase. Arrows fade over 24 seconds. The island also fades during play as beacons come online. The rain uses four frames at 8 Hz. Ambient life recedes as the eclipse approaches.

| Beacons | Wave 0 | Current |
|---|---|---|
| 0 | [![Archive 0](../terrace/after-0.png)](../terrace/after-0.png) | [![Current 0](after-0.png)](after-0.png) |
| 1 | [![Archive 1](../terrace/after-1.png)](../terrace/after-1.png) | [![Current 1](after-1.png)](after-1.png) |
| 2 | [![Archive 2](../terrace/after-2.png)](../terrace/after-2.png) | [![Current 2](after-2.png)](after-2.png) |
| 3 | [![Archive 3](../terrace/after-3.png)](../terrace/after-3.png) | [![Current 3](after-3.png)](after-3.png) |

## Assets

The original [expedition models](../../art/expedition/) were built with Blender 5.3.1. All new modelling work uses [Sculta](../../art/sculta/README.md). The current `maintenance.glb` includes the service equipment and contains 34,588 triangles. The current vehicle and robot assemblies replace their predecessors at draw time. CLove loads the prebuilt GLBs, including 30 named meshes for the island and 32 for combat. The sky wraps around the camera. Wet surfaces use baked reflections of static structures. Moving actors cast contact shadows. Reflections do not track moving actors or the camera. The authored terrain, player spawn and object positions have been preserved.

The [historic captures](../../art/coast/capture.py) use copies of the old yard under `art/coast/reference`. The current libraries keep geometry for free exploration. The renderer caches shader uniform locations and computes a bounding sphere when loading each mesh. It skips fully offscreen world meshes before submitting draw calls. The held flank, both weapons and island views matched with culling on and off.

## Frame pacing

Apple M4, OpenGL 4.1 Metal, 1920 × 1080, 4× MSAA, 120 FPS cap. The profiler measures complete update intervals after 60 warm-up frames. Threshold 16.600 ms (60.2 FPS). The final screenshot is taken after the last interval. Stage durations are in microseconds.

| 3,600 intervals each | Mean FPS | 95th percentile | Longest interval | At or above threshold |
|---|---:|---:|---:|---:|
| Island | 119.9 | 8.343 ms (119.9 FPS) | 11.156 ms (89.6 FPS) | 0 |
| Yard, live AI | 119.9 | 8.343 ms (119.9 FPS) | 40.154 ms (24.9 FPS) | 1 |
| Terrace, animated | 120.0 | 8.349 ms (119.8 FPS) | 8.374 ms (119.4 FPS) | 0 |
| Held flank | 119.0 | 8.341 ms (119.9 FPS) | 35.796 ms (27.9 FPS) | 13 |

In the final 14,400 intervals, 14 reached the threshold. During the slow live interval, the swap call occupied 38,865 µs. In the held view, 13 misses clustered between intervals 427 and 609, separated by 13 or 26 frames. The slowest of these spent 35,237 µs in presentation. This identifies the call where the wait occurred. It does not distinguish driver, GPU and compositor delays.

A separate A/B test submitted the 3D commands early with `glFlush` before the HUD. The two 1,800-interval trials with that change peaked at 88.019 ms (11.4 FPS) and 8.481 ms (117.9 FPS). Both control trials stayed below budget, peaking at 8.450 ms (118.3 FPS) and 8.419 ms (118.8 FPS). The experimental flush was removed. All four outputs matched the held frame byte for byte.

Before the Sculta pass, a run of 1,800 intervals per view recorded two misses on the terrace. At 18.821 ms (53.1 FPS), presentation took 18,497 µs. At 68.490 ms (14.6 FPS), presentation took 26,044 µs and event processing 41,714 µs, while rendering took 723 µs. The repeat separates polling from event handlers. Neither spike recurred. The old fixed study also ran clean for 1,200 intervals before culling, peaking at 8.458 ms (118.2 FPS). These measurements cannot establish a permanent fix. The samples cover steady gameplay and a repeatable pose. Loading, switching maps and user-controlled traversal can have different costs.

Run from the repository root with a release binary in `build/clove`.

```sh
export SDL_AUDIODRIVER=dummy
python3 -B tools/profile_aurelia.py --samples 3600 build/island.png
python3 -B tools/profile_aurelia.py --arena --samples 3600 build/yard.png
python3 -B tools/profile_aurelia.py --terrace 0 --samples 3600 build/terrace.png
python3 -B art/coast/capture.py --playable --samples 3600 --output build/held
```

`tools/check.sh` exercises the frustum math, both historical studies, the live yard route, mute, the island replay, and eight F7 views on software GL as well. Timing thresholds are specific to the M4 review machine.
