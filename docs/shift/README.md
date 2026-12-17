# Station 07 · The last service call

[Offline sequence](index.html) · [Island controls](../../opt/examples/fh/aurelia/README.md) · [Work orders](../../opt/examples/fh/aurelia/data/scenes/service.json)

Follow the orange cartridge from the first crate to the west wall. An interrupted shift can finish without a human supervisor. The second machine takes a longer route around the truck. If one lane is blocked, the mechanic can still finish the other job. The arena on F9 is a separate simulation.

| Empty forks | Lift | Transit |
|---|---|---|
| ![](01-pickup.jpg) | ![](02-lift.jpg) | ![](03-transit.jpg) |
| **Lower** | **Second machine** | **Withdraw** |
| ![](04-delivery.jpg) | ![](15-quay.jpg) | ![](05-release.jpg) |
| **Grip** | **Carry** | **Insert** |
| ![](06-grip.jpg) | ![](07-cartridge.jpg) | ![](14-insert.jpg) |
| **Offline** | **Lock contacts** | **Restored** |
| ![](08-offline.jpg) | ![](09-repair.jpg) | ![](10-powered.jpg) |
| **Return case** | **Second feed** | **Inspect** |
| ![](11-return.jpg) | ![](12-second.jpg) | ![](13-rounds.jpg) |

## Draw a service route

In the island editor press **F8 → P**. Choose a worker with **Tab**. Click to insert after the orange marker, drag to move a point, and press **F6** to save. Press **F8** to play. The two rows below use the same camera for each comparison. The first pair shows the route edit. The second pair shows the same crossing after reloading the saved scene, on the way out and back.

| Default lane | Two points added |
|---|---|
| ![Straight lane](route-before.jpg) | ![Saved route](route-edit.jpg) |
| **Outbound with cartridge** | **Return after handoff** |
| ![Outbound](route-transit.jpg) | ![Return](route-empty.jpg) |
| **Inspection path** | **Second forklift** |
| ![Two panel approaches](route-tech.jpg) | ![Longer route around the truck](route-second.jpg) |

Reproduce the captures and sample level with `python3 -B tests/aurelia/check_paths.py build/clove --capture build/routes`. The [test](../../tests/aurelia/paths.fh) edits a disposable copy, starts a new process and checks both directions, the inspection waypoint, the repair and final parking. The shipped island keeps its original work orders.

## What changes during play

- Each freight case and its skid share a separate kinematic Box3D body. The case moves only when on the forks. Each order owns one cartridge, on the case, in the claw or in its socket. Returning a case leaves the cartridge installed.
- Before a repair can start, a driver must unload and clear the bay. A scan can interrupt either machine. The technician's timer stops while offline. After both repairs the drivers park and the technician resumes inspections. R resets inventory and faults. F9 preserves them.
- F scans the cabinet. A repair restores local power independently of the three player beacons. The glow and sparks are meshes. Only the body of the cabinet has collision. The cartridge, tines and tool tips have no independent rigid bodies.
- Three forward rays check for people, crates and vehicles. Workers stop and resume on their assigned paths. They cannot choose an alternative lane. The two lanes use separate delivery bays.

## Reproduce

The [capture tool](../../tests/aurelia/capture_shift.py) replays the active FH game and Box3D simulation at 60 ticks per second. It changes the observation point after stepping. All frames are from CLove, with no simulation overrides. To regenerate full-resolution images from the repository root, run

```sh
python3 -B tests/aurelia/capture_shift.py build/service-photos
SDL_AUDIODRIVER=dummy python3 -B tests/aurelia/check_shift.py build/clove
SDL_AUDIODRIVER=dummy python3 -B tools/profile_aurelia.py --samples 13200 build/shift.png
```

[The regression](../../tests/aurelia/shift.fh) holds the first machine for 90 seconds of simulation, verifies the independent second repair, runs both jobs, blocks and clears a lane, interrupts the technician with the scanner, changes maps mid-load and checks the reset. [The gallery test](../../tests/aurelia/check_gallery.js) checks navigation and local links.

## Apple M4 · 1080p · OpenGL 4.1 · 4× MSAA

From the island spawn, 13,200 measured intervals covered 6,617 simulation steps.
Mean throughput was **119.7 FPS**. Median interval was 8.334 ms (120.0 FPS) and p95 was 8.343 ms (119.9 FPS).
Six intervals reached 16.6 ms (60.2 FPS). Their durations were 79.524 ms (12.6 FPS), 16.918 ms (59.1 FPS), 17.817 ms (56.1 FPS), 70.718 ms (14.1 FPS), 19.987 ms (50.0 FPS) and 17.208 ms (58.1 FPS). These reciprocals describe individual intervals.

The two longest intervals spent 76,952 µs and 66,750 µs presenting frames. One other outlier had a 15,406 µs render stage. Box3D p95 was 21 µs. FH and calls into native functions excluding step and finish cost 2,074 µs median and 3,336 µs p95. That measurement includes rendering calls, so it cannot isolate script or navigation cost. The 1,500 µs script target remains unverified. These results include the new work orders and the original island. They do not measure an A* implementation.
