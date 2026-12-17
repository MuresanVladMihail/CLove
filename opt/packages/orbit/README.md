# Orbit for CLove

Orbit is a small FH game library. Group sprites, models and custom objects, animate a sheet, bind keys to actions and step a Box3D scene. Each object owns its methods, so `player.setVelocity(120, 0)` works without passing an extra argument.

[Browse the visual guide](index.html) · [Sunskip source](examples/2d/main.fh) · [Harbor source](examples/3d/main.fh)

[![Sunskip 2D with six stars over a bay](docs/flight.png)](examples/2d/main.fh)

[![Harbor 3D with a rover and a lighthouse](docs/harbor.png)](examples/3d/main.fh)

## Run the examples

Use a CLove build with FH and the `love.*` API. Harbor also needs the `CLOVE_3D` build option enabled. Run these commands from the CLove checkout after building `build/clove`.

```sh
CLOVE="$PWD/build/clove"
(cd opt/packages/orbit/examples/2d && "$CLOVE")
(cd opt/packages/orbit/examples/3d && "$CLOVE")
```

With a standalone copy of Orbit, use an absolute path for `CLOVE` and start each example from its own directory. All art is included. Python is optional and only used to rebuild the Harbor asset with `python3 examples/3d/build_harbor.py`.

| Example | Goal | Controls |
| --- | --- | --- |
| Sunskip | Collect the six stars above the bay | WASD or arrows to fly, R to restart |
| Harbor | Inspect a lighthouse and a physics-driven rover | A/D or arrows to orbit, Space to drop the rover, R to reset the view |

Escape closes either example.

## Install

Copy `orbit.fh`, `core.fh`, `sprites.fh` and `space.fh` together into `packages/orbit/` under your game's directory. Include the entry point once. The library leaves your game callbacks and window configuration to you. Asset paths resolve from your game's directory.

This complete `main.fh` moves a rectangle with A and D and exits with Escape. It needs no artwork.

```fh
include "packages/orbit/orbit.fh"

fn love_load() {
    let actors = OrbitGroup();
    let player = actors.add(OrbitRect(80, 90, 32, 24, [51, 218, 201]));
    let input = OrbitInput().bind("left", "a").bind("right", "d").bind("quit", "escape");
    return {"actors":actors, "player":player, "input":input};
}

fn love_update(dt, game) {
    game.input.update();
    if (game.input.pressed("quit")) { love.event.quit(); }
    let speed = 180;
    game.player.setVelocity(game.input.axis("left", "right") * speed, 0);
    game.actors.update(dt);
}

fn love_draw(game) {
    game.actors.draw();
}

fn main() {}
```

## Groups and time

- `OrbitNode()` gives an object `alive`, `visible` and `active` flags. Add your own `update(dt)` and `draw()` closures. `kill()` and `revive()` preserve visibility and activity.
- `OrbitGroup()` is a node that can contain groups, nodes and plain FH maps. `add(item)` returns the item. `size()` includes dead entries. `remove(item)` unlinks the first match. Iteration follows insertion order. Removing a future entry skips it immediately. New entries wait for the next traversal.
- `update(dt)` skips inactive or dead entries. `draw()` skips hidden or dead entries. `each(visit)` visits live entries and `each(visit, true)` includes dead entries.
- `recycle(factory)` revives the first reusable dead node, or calls the zero-argument factory and adds its result. Reset any state specific to the next use. Keep separate pools for different node types.
- `OrbitClock(hz=60, maxSteps=6)` accumulates seconds. `clock.update(dt, tick)` invokes `tick(stepSeconds)` and returns the number of steps. Catch-up is capped after long stalls. `time` is simulated time and `alpha` is the leftover fraction for interpolation.

```fh
let sparks = OrbitGroup();
let makeSpark = fn() { return OrbitRect(0, 0, 3, 3, [255, 195, 91]); };
let spark = sparks.recycle(makeSpark).setPosition(40, 60).setVelocity(0, -30);
spark.kill();
```

## Controls

Bind a string or an array of equivalent keys. Call `update()` once per input sample. `pressed` and `released` are edges, while `down` stays true as long as any bound key is held. Opposite directions cancel. Supply a function to `OrbitInput(readKey)` to inject a keyboard reader for tests.

```fh
let input = OrbitInput().bind("left", ["a", "left"]).bind("right", ["d", "right"]);
input.update();
let horizontal = input.axis("left", "right");
```

## 2D motion and animation

Positions use the top-left corner in world units. Velocity and acceleration use seconds. Rectangles and sprites share `x`, `y`, `width`, `height`, `vx`, `vy`, `ax`, `ay`, `setPosition(x, y)`, `setVelocity(vx, vy)` and `setScale(factor)`. Changing scale updates the bounds from the original dimensions. `a.overlaps(b)` checks for positive overlap of live, axis-aligned bounds. It does not resolve collisions.

```fh
let sheet = OrbitSheet("skimmer.svg", 120, 60);
let pilot = OrbitSprite(sheet, 120, 236).animate("glide", [0, 1], 8).play("glide");
let star = OrbitSprite("star.svg", 315, 204);
if (pilot.overlaps(star)) { star.kill(); }
```

- `OrbitRect(x, y, width, height, color)` accepts RGB or RGBA components in the range 0–255. Omit the color for white.
- `OrbitSprite(source, x=0, y=0, frameWidth=null, frameHeight=null)` takes an image path, a native image or an `OrbitSheet`. The whole image is one frame by default. Share a sheet to reuse the image and quads across many sprites.
- Sheet frames start at zero and run left to right, then top to bottom. Cells must divide the image exactly. `animate(name, frames, fps, loop=true)` registers a clip. `play(name)` preserves playback if already playing. `play(name, true)` restarts. A non-looping clip holds its last frame and sets `finished` after the last frame duration.
- For a custom drawing function, create `OrbitActor2D(x, y, width, height)` and assign its `paint(screenX, screenY, screenWidth, screenHeight)` closure.
- Assign an `OrbitCamera(width, height, zoom=1)` to each scrolling actor's `camera` field. Call `camera.follow(player)` after movement or `centerOn(x, y)` at any time. `worldToScreen(x, y)` and `screenToWorld(x, y)` return coordinate pairs. Keep the HUD camera null for fixed placement.

## 3D models and physics

The following setup uses the named meshes inside [harbor.glb](examples/3d/harbor.glb). Put the asset alongside your game's `main.fh`. Coordinates use metres with +Y up, camera forward along −Z and angles in radians.

```fh
let world = OrbitWorld3D("harbor.glb");
world.add(OrbitModel("station").setPosition(3, 0, -3)
    .setRotation(0, 0.45, 0).setScale(0.9));
world.spawn("static", null, 0, -0.5, 0, 7, 0.5, 7);
let rover = world.spawn("rover", "rover", 0, 4, 0, 1.2, 0.84, 1.6);
let view = OrbitView3D(-4, 3, 8).lookAt(0, 1.8, 0);
view.sky = "sky";
view.water = "sea";
```

Call `world.update(dt)` from `love_update` and `view.draw(world, world.clock.time)` from `love_draw`. Store the world and view on your game state between callbacks. Draw your 2D overlay after the view returns.

- `OrbitWorld3D(path)` loads the engine's single active scene and acts as a group. Loading a new scene invalidates previous models and body IDs. The world steps its children and Box3D at 60 Hz. Set `world.active = false` to pause simulation.
- `OrbitModel(mesh)` wraps a named mesh. Chain `setPosition(x, y, z)`, `setRotation(pitch, yaw, roll)` and `setScale(scale)`. Draw it inside an active 3D pass.
- `world.spawn(kind, mesh, x, y, z, hx, hy, hz, yaw=0)` adds a body at its centre with half-extents. Supported kinds are `static`, `player`, `cargo`, `rover` and `patrol`. Use a null mesh for an invisible collider. The player capsule needs a half-height greater than its radius.
- `OrbitBody(id, mesh)` wraps an existing native body. `position()` returns an XYZ array. `move(vx, vz, jump=0, yaw=0)` controls a player, rover or patrol. `place(x, y, z, yaw=0)` resets velocity and enables the body. `kill()` disables physics. `revive()` restores the saved position with zero yaw. Use `place` for another orientation. Removing a body from a group alone leaves its physics enabled.
- `OrbitView3D(x, y, z)` exposes `setPosition(x, y, z)`, `lookAt(x, y, z)`, `yaw` and `pitch`. Optional `sky` and `water` names select the sky and water layers. `draw(scene, time=0)` brackets the rendering pass and closes it even on a drawing error.

## Verification

Run from the package directory with `CLOVE` set to the absolute path of your CLove executable. Both commands need a working graphics context. The first suite can run with a 2D build.

```sh
(cd tests && CLOVE_NO_ERROR_SCREEN=1 "$CLOVE")
(cd examples/3d && ORBIT_TEST=1 CLOVE_NO_ERROR_SCREEN=1 \
    CLOVE_SCREENSHOT_FRAME=30 CLOVE_SCREENSHOT="$PWD/harbor-test.png" "$CLOVE")
```

The core and 2D tests print `CLOVE_TEST_OK` after drawing. Harbor prints `ORBIT_3D_OK` after checking model transforms, errors, fixed stepping, pause, body movement and revival. Check that the screenshot was written to confirm rendering completed.
