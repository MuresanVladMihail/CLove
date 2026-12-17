---
name: clove-3d
description: Debug and verify real-time 3D games across native C, FH scripts and C# ports. Use for first-person aiming, camera and viewport math, Sculta modelling, GLB and collision alignment, scene editing, replay and frame pacing. Includes CLove and Box3D examples. Skip ordinary 2D and documentation-only tasks.
---

# Trace a 3D bug from input to the rendered frame

Start with the user's reported view and the smallest repeatable input. Record the build, map, camera, tick, resolution, scale factor and renderer. Save a frame **before** changing the project. Make a separate copy of the scene for editor and conversion tests. Preserve existing save data, mute settings and project-specific art direction.

## Model assets

Always use **Sculta** to create or revise 3D models, including prototypes. Preserve the editable source, evaluate with `--strict`, inspect the GLB and PNG/SVG previews, then check scale, pivot and collision in the game. Keep legacy Blender files as archives. For CLove commands see [the modelling workflow](references/clove-fh.md#sculta-modelling).

## Locate the boundary

1. Trace the value from input through the fixed step, native call, returned state and draw pass. Identify the owner of the source data. A scene stores authored placements, the physics world owns live transforms, and a renderer may add bob or recoil. A visual offset must not silently change a collision shape.
2. Write down units, axis directions, quaternion ordering, rotation signs, the local origin and whether a vector is a point or a direction. Include the difference between window units and framebuffer pixels. Test one translated, rotated fixture before converting a whole scene.
3. Pick the actual stack. In CLove use [the C and FH workflow](references/clove-fh.md). For another engine, a C# port or an aspect ratio bug use [the coordinate and timing checks](references/portable-3d.md). The C# example uses System.Numerics. CLove itself uses C and FH.
4. Isolate one failure with a state assertion, then check the image. An event at the wrong origin needs a simulation fix. A correct event with a disconnected trail needs a rendering check. Preserve a deterministic input for both.
5. Exercise the boundary again after pause, restart, map replacement and a low frame rate. A new scene can reuse an integer identifier. Resolve saved references through stable document IDs and reject stale handles.

## Choose a probe

| Symptom | First measurement | Regression to keep |
|---|---|---|
| A shot emerges from the reticle | Log eye, world muzzle, aim point, shot event and first swept segment | Fire at a fixed target, then repeat with low cover between eye and muzzle. Verify cover stops damage. |
| Picking drifts on a second monitor | Compare pointer units, active viewport origin, drawable size and render scale | Project a point, unproject the pixel and intersect the same plane. Test corners, not just the centre. |
| A model seems correct until it rotates | Inspect the local pivot, bind pose, axis conversion and collision half-extents | Rotate by a quarter turn around each axis and compare a named mount to the rendered part. |
| An authored route disappears or moves | Compare editor document, serialized JSON and simulation state | Save to a copy, exit, reload in a fresh process, observe every stop in both directions and compare the file bytes. |
| A frame stalls while physics looks cheap | Record whole-frame intervals and separate update, rendering, presentation and waiting | Repeat the same trace in a release build, keeping all outliers. Compare median, p95, worst interval and missed budget count. |

## Close the task

Keep comparisons at the same tick and camera. State which inputs changed, what passed, what remains untested and where a second developer can reproduce it. A screenshot demonstrates an appearance. Test controls with real callbacks and verify hits, saves and state transitions independently. When a project is paused, leave its starting commands and status accessible and wait for an explicit request to resume feature work.
