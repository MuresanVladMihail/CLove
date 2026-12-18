# Coordinate systems, aspect ratio and timing

Use the host engine's actual transforms and projection. The C# sample below is a portable mathematical example for a port. It has no dependency on a CLove binding and has not been compiled in this project.

## Camera and barrel

Record the coordinate basis, handedness, forward axis, depth convention, radians or degrees and local length units. Separate object space, tool space, world space, camera space, clip space and UI pixels. Convert imported models exactly once. A position includes translation. A direction uses rotation only and should have unit length before multiplying by speed.

A camera ray answers what the player points at. A second query answers what the barrel can reach. Select the nearest valid target or blocking surface within weapon range on the camera ray. If there is no hit, use a point at maximum range. Exclude the shooter and their held model. Transform the weapon socket from its **animated firing pose**. When the held model uses a separate projection, first map the socket through the correct view transform. A local mesh vertex on its own has no world position.

```csharp
using System.Numerics;

// right, up and forward must be orthonormal world-space camera axes.
// socket is in camera metres, with positive Z defined as forward here.
static Vector3 Muzzle(Vector3 eye, Vector3 right, Vector3 up,
                      Vector3 forward, Vector3 socket)
{
    return eye + right * socket.X + up * socket.Y + forward * socket.Z;
}

static Vector3 LaunchDirection(Vector3 muzzle, Vector3 focus, Vector3 forward)
{
    Vector3 delta = focus - muzzle;
    return Vector3.Dot(delta, forward) > 0f ? Vector3.Normalize(delta) : forward;
}
```

With eye (0, 1.6, 0), right +X, up +Y, forward −Z and socket (0.25, −0.2, 1), expect muzzle (0.25, 1.4, −1). A focus at (0, 1.6, −10) should yield a direction with X negative, Y positive and Z negative. Rotate the camera a quarter turn toward +X and check that the offset rotates too. Repeat while aiming and crouching.

Before launching, sweep from eye to socket against solid cover. If blocked, resolve the contact there and consume the shot once. For a live projectile sweep from its previous position to the proposed position at each fixed step. Compare hits by distance on that segment. Render a trail only over the distance travelled and clip it to any impact. For a hitscan weapon trace from the muzzle to the chosen focus instead of scheduling a moving body. In a C# host keep query buffers reusable if profiling shows collection pressure.

## Aspect ratio and point picking

For a perspective camera with vertical field of view `fovY`, viewport size `W × H` in drawable pixels, and square pixels, set `aspect = W / H` using real division. Then `fy = 1 / tan(fovY / 2)` and `fx = fy / aspect`. If a framework owns the projection matrix, read that matrix and its inverse from the same frame used to render. Use the actual viewport after letterboxing.

For top-left window coordinates, multiply the pointer by the drawable-to-window scale for each axis and subtract the viewport origin. Reject clicks outside the viewport. For viewport-relative pixels `(x,y)` compute `nx = 2*x/W - 1` and `ny = 1 - 2*y/H`. With a symmetric camera the ray is proportional to `forward + right * nx/fx + up * ny/fy`. For an off-centre lens, orthographic camera or reversed depth use the engine's unprojection and matching near/far conventions. Do not divide a ray parallel to the placement plane by its nearly zero denominator.

Test 16∶9, 4∶3 and ultrawide viewports, then move between 1× and 2× backing scales. Verify that a circle remains round, a ray at screen centre stays on the reticle, and a projected corner object can be picked within one drawable pixel. Preserve the grab offset while dragging. A complete drag should produce one undo entry. Check safe areas separately from world projection.

## Replays and timing

Read held controls once per rendered update. Queue discrete presses until one fixed step consumes them. Cap catch-up work and clear stale accumulation at pause boundaries. A multi-step update must not apply a single reload, jump or toggle twice. In a render loop with interpolation use the same presentation time for weapon, attachments and effects. Compare authoritative positions on simulation ticks.

Measure a release build with the same resolution, AA, scene, seed, camera and input. Exclude a declared warm-up and retain outliers. Compare CPU simulation, scripting and allocations, draw submission, GPU completion if instrumented, presentation and frame limiting. Blocking in present can include waiting for the compositor or refresh. A duration spent in one stage cannot establish total FPS.

For full frames, throughput is completed frames divided by total elapsed seconds. An individual 16.67 ms interval corresponds to about 60 FPS and a 33.33 ms interval to about 30 FPS. Use `1000 / milliseconds` for an interval's reciprocal. Report p95 and the worst frame alongside the mean. If a repeat run no longer shows a spike, say how many frames were measured and whether it reproduced.
