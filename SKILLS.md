# CLove scripting reference (FH)

Before editing, read [AGENTS.md](AGENTS.md) and [the current milestone](docs/PROGRES.md).
The source of truth is the registration table of each file in `src/fhapi/` and
the optional desktop modules in `src/scene3d/`. A script calls every engine function
as `love.area.name(...)` (`love.graphics.draw`, `love.ui.begin_window`,
`love.graphics.batch.add`), or as a method on the resource it returns
(`image:draw(x, y)`). The tables register internal names such as
`love_graphics_draw`, which no script can call: writing one is the error <!-- dotted-convert: keep -->
"unknown variable or function".

## Reusing the 3D guide

Start with [clove-3d](.agents/skills/clove-3d/SKILL.md) for camera, collision,
editor and frame pacing problems. Read the [CLove and FH notes](.agents/skills/clove-3d/references/clove-fh.md)
for this repository. The [portable notes](.agents/skills/clove-3d/references/portable-3d.md)
cover aspect ratios, HiDPI picking and a C# example using System.Numerics.
To reuse it in another assistant, copy the whole `clove-3d` directory or
supply `SKILL.md` together with the two reference files as Markdown.

## FH namespaces, native resources and Orbit

```fh
let pixels = love.graphics.newImageData(32, 16);
assert(love.image.getWidth(pixels) == 32);
assert(pixels:getWidth() == 32);
let width = love.image.getWidth;
assert(width(pixels) == 32);
```

Keep a reference to a repeatedly used function in a local variable inside hot
loops. Preserve compound names such as `love.ui.begin_window` and
`love.graphics.batch.setTexture`. `love` is the engine map. Avoid shadowing it.
Native methods use a colon. Only call module operations whose first argument is
the correct resource type. FH closures in [Orbit](opt/packages/orbit/REFERENCE.md)
use the dot syntax and capture the receiver.

```fh
include "packages/orbit/orbit.fh"
fn love_load() {
    love.scene.load("models/aurelia.glb");
    let group = OrbitGroup();
    group.add(OrbitModel("station"));
    group.add(OrbitModel("island"));
    return group;
}
fn love_draw(group) {
    love.scene.begin(0, 2, 6, 0, 0, 0);
    group.draw();
    love.scene.finish();
}
fn main() {}
```

This example uses the Aurelia game root and its shared Orbit package.
Build with `-DUSE_FH=ON -DCLOVE_3D=ON` for the desktop example. See the
[3D API](opt/examples/fh/aurelia/README.md) for units, transforms and constraints.
Between `love.scene.begin` and the first draw call, optionally set
`love.scene.lighting(a, b, blend, azimuth, elevation, radius, eclipse[, twilight])`.
The optional array holds the parent planet’s azimuth, elevation and angular radius in radians, then grain strength. Omitting it keeps the original lighting.
Each palette contains four `#RRGGBB` strings in sky, horizon, light and
shadow order. See [the terrace pass](opt/examples/fh/aurelia/game/world/terrace.fh)
for interpolation and the archived GLB on F7 → Tab. Use layer 4 for a
camera-centred painted sky at the far plane. Layer 1 keeps the procedural
sky. Layer 0 world meshes are culled conservatively using local bounding
spheres. The [playable maps](docs/expedition/README.md) share the common
`visor.fh` helpers. Keep both maps and the archive reproducible.
Always use [Sculta](art/sculta/README.md) for 3D modelling, including prototypes
and changes to existing assets. Blender sources are archival. Use strict
evaluation and the CLove inspection fixture. Preserve the raw GLB and
bake a separate library with game palette UVs before shipping. The active
vehicles and robot assemblies live in `models/maintenance.glb`. Run `python3 -B
art/sculta/build.py --check` to compare them with the Sculta sources.
Use [the visual guide](opt/packages/orbit/index.html) for 2D and 3D examples.
Run `tools/check.sh` after code changes. Regenerate editor catalogues using
`python3 -B tools/Sublime/CLove/update_api.py` after a change to the API.

On a developer's computer, run every game with `CLOVE_HIDDEN=1`: tests,
screenshots, bots. Nothing appears on screen -- no window, no Dock icon, no
focus taken -- and the game, its sound, injected input and screenshots work as
usual, and the log says `Hidden window (CLOVE_HIDDEN): ...`. Hidden mode hides
the screen only: add `SDL_AUDIO_DRIVER=dummy` too, or the game's music and
sounds play through the speakers of whoever is working. Run the bare
`build/clove`: started from inside a `.app` bundle, macOS gives it a Dock icon
all the same (its log says so). `tools/check.sh`, `tests/run_tests.sh` and the
test scripts do it unless `CLOVE_HIDDEN=0` is set. To look at a frame, take it:

```sh
CLOVE_HIDDEN=1 SDL_AUDIO_DRIVER=dummy CLOVE_SCREENSHOT=/tmp/frame.png CLOVE_SCREENSHOT_FRAME=120 ./clove
```

`CLOVE_SCREENSHOT=<png>` saves frame `CLOVE_SCREENSHOT_FRAME` (60 by default)
and quits; `CLOVE_ERROR_SCREENSHOT=<png>` saves the error screen instead. On
macOS and Linux (Mesa) a hidden picture is the frame the window would have
shown, byte for byte; where the engine has to draw offscreen instead (the log
says `drawn offscreen`), a pixel on a smoothed edge can differ by up to a
quarter of full intensity (CLAUDE.md, "Hidden runs"). A hidden run is always
windowed: a fullscreen game is drawn and photographed at its windowed size. A
hidden run with a script error prints it and exits 1 without the error screen,
unless `CLOVE_ERROR_SCREENSHOT` asks for its picture.

## F9 duel bindings

The 3D build exposes five functions in `love.arena`. The [controller](opt/examples/fh/aurelia/game/arena/arena.fh)
uses one native handle per yard and a fresh snapshot after each 60 Hz step.
Read [the event contract](docs/CONTRACTS.md#arena-f9) before extending it.

```fh
let duel = love.arena.new(combatJson, sceneJson, porterSource);
love.arena.step(duel, x,y,z,eyeY,yaw,pitch,fire,sprint,crouch,reload,swap,moving,scan);
let state = love.arena.state(duel);
let accepted = love.arena.reload(duel, updatedPorterSource);
love.arena.restart(duel);
```

Coordinates are metres, angles radians and controls booleans. Reload, swap and
scan are single-tick requests. Fire is held for automatic fire or charging.

The short call above fires along the eye line. Station 07 appends three arguments
after `scan` to fire from the barrel. Pass all of `rightM, upM, forwardM` in
camera metres from [the animated tool pose](opt/examples/fh/aurelia/game/arena/weapon.fh).
Depth must be positive and the offset must fit within weapon range. Yaw and
pitch rotate the offset into world space. Read the `shot` event for the launch
position and `state.shots[i].age` for the number of simulation steps travelled.

Use `python3 tools/profile_aurelia.py --arena --samples 1200` for frame times
and their FPS equivalents. It runs hidden, so its "present" phase times no
swap; `CLOVE_HIDDEN=0` profiles in a window on screen, only when the person at
the computer agrees to it. Keep the 60 Hz simulation independent of presentation.

## The shape of a game

```php
fn love_load() {
    # called once; return value is passed to love_update/love_draw as the game
    # state ("self")
    let self = {};
    self.img = love.graphics.newImage("player.png");
    return self;
}

fn love_update(dt, self) {
    # called every frame; dt is seconds since last frame
}

fn love_draw(self) {
    # called every frame after update
    love.graphics.draw(self.img, 100, 100);
}

fn main() {}   # required entry point
```

Optional window settings live in `config.fh`:

```php
fn love_config(c) {
    c.window_title  = "My Game";
    c.window_width  = 800;
    c.window_height = 600;
    c.window_vsync  = true;
    # window_resizable, window_fullscreen, window_icon, window_bordless ...
}
```

## Lifecycle & input callbacks (all optional — define the ones you need)

- `love_load()` / `love_update(dt, self)` / `love_draw(self)`
- `love_focus(focused)` , `love_mousefocus(focused)` , `love_quit()`
- `love_visible(visible)` , `love_lowmemory()` — the app left / came back to
  the screen, memory is short (iOS; see "App lifecycle" below)
- `love_keypressed(key)` , `love_keyreleased(key)` , `love_textinput(text)`
- `love_resize(w, h)` — the window was resized; two real arguments
- `love_mousepressed(m)` , `love_mousereleased(m)` , `love_wheelmoved(y)`
- `love_touchpressed(t)` , `love_touchmoved(t)` , `love_touchreleased(t)` —
  fingers on a touch screen (see "Touch" below)
- `love_joystickpressed(j)` , `love_joystickreleased(j)` — `j = [id, button]`;
  see "Gamepads" below

An error in one of them stops the game with that error, reported once with
its traceback. No input, window or lifecycle callback runs after it, not
even for the rest of the input that came in the same frame; `love_quit()`
still does, to clean up.

The two mouse-button callbacks take **one** argument, an array
`[x, y, button, istouch]` — not separate arguments — with `button` one of
`"l"`, `"r"`, `"m"`, `"wu"`, `"wd"`. `istouch` is `true` when SDL made the
event up from a finger or a pen on a touch screen (it turns the first finger into the
left button, which is how a mouse-driven game works on a phone unchanged); a
game that handles `love_touch*` itself can skip those. `love_resize` takes
two, the way LÖVE's does.

`love_focus` and `love_mousefocus` come off the SDL window event, the way
LÖVE dispatches `love.focus` and `love.mousefocus`. `love_focus` used to be
*polled*: it ran at the top of every frame and fired unconditionally, so a
game got sixty identical calls a second. Diffing the value would have stopped
the flood but not fixed the design — a poll cannot see a transition that
begins and ends inside one frame (alt-tab away and back quickly), and it
reports the change a frame late, because the event pump runs at the end of
the loop. `love.window.hasFocus()` / `hasMouseFocus()` still answer the
current state when that is what you want.

A resizable window (`c.window_resizable` in `config.fh`) now updates the 2D
projection and the GL viewport for you when the user drags its edge — before,
only a script-driven resize did, so a dragged window kept drawing the scene
into a corner of itself. `love.window.getWidth()`/`getHeight()` ask SDL
directly and are correct either way; `love_resize` exists because polling a
size cannot tell you *that* it changed.

The engine pumps SDL events at the *end* of a frame, after `love_update` and
`love_draw` (`fh_main_loop` in `src/fh_mainactivity.c`), so a press reaches
these callbacks and is acted on by the next update. That matters for anything
click-precise: `love.mouse.isDown()` only reports the button's state at the
moment `love_update` ran, which drops a click whose press and release fall in
one frame and reads whatever position the pointer has drifted to since. Latch
the event and use the position it carries. `opt/examples/fh/editor` does this
for its gizmo handles.

The same holds for the keyboard, and it bites twice. `love.keyboard.isDown()`
misses a key tapped between two frames, so one-shot commands belong in
`love_keypressed`; and a modifier read *later*, when the shortcut is handled,
may already have been released — Ctrl+S arrives as a bare S. Read the modifier
inside the callback, where the key that triggered it is still down, and carry
it with the event. Keep polling for what is genuinely held, like an arrow key
panning a camera.

`love.event.quit()` ends the game; `love.event.reload()` requests a reload.
On iOS `love.event.quit()` ends the app process too (the tests rely on it),
but a game shipped to the App Store must not offer a way to quit: Apple
rejects apps that close themselves. Leave the quit button out of the iOS
menu (`love.system.getOS() == "iOS"`).

### Touch — `src/fhapi/touch.c`

```php
fn love_touchpressed(t)  { }   # t = [id, x, y, dx, dy, pressure, pen]
fn love_touchmoved(t)    { }
fn love_touchreleased(t) { }   # t = [id, x, y, dx, dy, pressure, pen, canceled]

let all = love.touch.getTouches();   # [[id, x, y, pressure, pen], ...], lowest id first
let p = love.touch.getPosition(1);   # [x, y], or null if finger 1 is not down
```

- `id` is a small integer: the lowest one no other finger holds, starting at
  1, and the same for as long as that finger stays down. Two fingers are 1
  and 2; if 1 lifts while 2 stays, the next finger down is 1 again.
- `x`, `y`, `dx`, `dy` are in the pixels `love.graphics.getWidth()` /
  `getHeight()` use — the same space as drawing and the mouse callbacks (on
  iOS every one of those is in pixels, 2622 x 1206 on an iPhone 17).
- `pressure` is 0..1, and 1 on screens that cannot measure it (most of them,
  and the Simulator; every current iPhone), LÖVE's rule. A released finger
  reports the pressure it last had.
- `pen` is `true` for a pen's tip — an Apple Pencil on an iPad — and `false`
  for a finger. A pen measures its pressure: 0 is the lightest touch, not
  "unknown", and pressing harder without moving arrives as `love_touchmoved`.
- On release, `t[7]` is `false` for a normal lift and `true` if a system
  gesture, alert or background transition canceled the touch. In both
  cases clear the capture. Only a normal lift should confirm a tap.
  For older engines, check `len(t) > 7 && t[7]` before treating it as canceled.
- Only touch screens count: a Mac trackpad's fingers are in trackpad space,
  not the window's, and are left out.
- SDL keeps turning the first finger into the mouse as well, so both
  `love_mousepressed` (with `istouch` true) and `love_touchpressed` fire for
  it (a pen too). Handle one or the other.
- Desktop, no touch screen: `CLOVE_MOUSE_TOUCH=1` in the environment makes
  the mouse act as a finger too, to try touch code with a mouse.

### Haptics — `src/fhapi/haptics.c`

```php
love.haptics.impact("light");          # light, medium, heavy, soft or rigid
love.haptics.impact("soft", 0.4);      # and how strong, 0..1 (1 if left out)
love.haptics.selection();              # one step of a list or a dial
love.haptics.notify("success");        # success, warning or error

# a vibration that lasts as long as the finger rubs
love.haptics.startTexture(0.3, 0.1);   # intensity, sharpness, both 0..1
love.haptics.updateTexture(0.6, 0.1);  # as often as every frame
love.haptics.stopTexture();
```

- An iPhone plays them. Everywhere else (desktop, iPad, the Simulator) each
  call does nothing and returns `false`, so no `if` is needed around them.
  `love.haptics.isSupported()` is for the options menu: hide the line that
  would do nothing.
- They return `true` when the system took the tap, not when it was felt: iOS
  does not tell an app that the player has haptics off in the settings.
- Offer a vibration option all the same. The single taps follow the system's
  *System Haptics* switch by themselves; whether the texture does is not
  documented by Apple.
- One texture plays at a time; starting again changes the one that plays. It
  ends when the app leaves the front (a call, the control centre, the home
  screen) and does not come back by itself: `updateTexture` then returns
  `false`, so call `startTexture` while the finger rubs and it restarts. Stop
  it in `love_touchreleased`.
- A name or a type that is wrong is an error on every platform; numbers
  outside 0..1 are brought inside.
- The motor's start-up delay is taken care of: a finger that lands wakes the
  taps the game has used before.

### Tilt — `src/fhapi/motion.c`

```php
love.motion.start();                   # false where there is no sensor
let t = love.motion.getTilt();         # [x, y], once a frame
love.motion.recenter();                # from now on, this pose is [0, 0]
love.motion.stop();
```

- For light that moves over gold, nacre or varnish as the phone turns in the
  hand: `x` is above 0 with the right edge of the picture down, `y` with the
  top edge leaned away. Each is the sine of the angle from the resting pose:
  10 degrees read 0.17, 30 read 0.5; never beyond -1..1.
- The resting pose is the one at `start()` or `recenter()`. Call `recenter()`
  when a screen opens; the tilt eases to 0, nothing jumps. A turned screen
  and the return from the background recenter by themselves.
- Already smoothed (about an eighth of a second). It comes from gravity
  alone, so turning on the spot with the phone upright changes nothing, and
  iOS shows no permission prompt.
- The sensor runs from `start()` to `stop()`, and not in the background. Stop
  it on screens that do not use it: it costs battery.
- Desktop and the Simulator have no sensor: `start()` and `isSupported()` are
  `false`, the tilt stays `[0, 0]`. `CLOVE_TILT=0.3,-0.2` in the environment
  stands in for one on any platform and always reads that tilt, for looking at
  an effect or a screenshot.

### Purchases — `src/fhapi/store.c`

One-time purchases on iOS ("unlock the whole game"), through StoreKit 2.

```php
let FULL = "com.mystudio.mygame.full";   # the product id from App Store Connect

fn love_load() {
    love.store.load([FULL]);              # at every start: also finds what is owned
}

fn full_game() {                          # no store here: nothing is locked
    return !love.store.isAvailable() || love.store.isOwned(FULL);
}

let p = love.store.getProduct(FULL);      # null until "products" has come
if (p != null) { love.graphics.print(p.name + "  " + p.price, 20, 20); }

love.store.buy(FULL);                     # Apple's window comes up
love.store.restore();                     # the "Restore Purchases" button

fn love_store(e) {                        # optional; e.kind, e.id, e.reason
    if (e.kind == "purchased") { }        # paid: open the rest
}
```

| `e.kind` | What happened | `e.id` |
|---|---|---|
| `"products"` | names and prices are here | `null` |
| `"noproducts"` | they are not; `load()` again when the player opens the shop | `null` |
| `"purchased"` | paid. Also minutes or days after a `"pending"` | the product |
| `"cancelled"` | the player closed Apple's window; say nothing | the product; `null` for a restore |
| `"pending"` | waits for a parent's approval or the bank; nothing is owned yet | the product |
| `"failed"` | nothing was bought or restored | the product; `null` for a restore |
| `"restored"` | `restore()` is done: ask `isOwned()`, there may have been nothing. Or, with an id, an earlier purchase was found at the start | `null`, or the product |
| `"revoked"` | refunded: lock it again, keep the player's progress | the product |

`e.reason` says why for `"noproducts"` and `"failed"`: `"network"`,
`"notallowed"` (purchases are off on this phone), `"noproduct"` (the App Store
listed nothing for that id), `"unverified"` or `"other"`; else `null`. After
`load()`, `"noproduct"` does not rule out a missing connection: StoreKit may
answer with an empty list instead of an error. So tell the player for both that
the App Store cannot be reached right now, and offer to try again.

- **`isOwned()` decides, events only say when to look.** It is right from
  `load()` on, at once and without a network, for anything this device has seen
  bought. On a new phone it turns true a moment later, with `"restored"`.
- **`isAvailable()` is about the platform**, not the player: it stays `true` on
  an iPhone where a parent has switched purchases off, so the test above does
  not give the game away there. On desktop it is `false`, every other call
  answers `false` or `null`, and `love_store` is never called.
- `buy()` and `restore()` answer whether they started, and each that started
  ends in exactly one event. They do not start while `isBusy()`; `buy()` also
  not before the product's `"products"`, nor for one that is owned.
- **Never write a price in the game.** `p.price` has the player's currency and
  Apple's current price. Without it, show the button without a number, or say
  that the store cannot be reached.
- Apple's window takes the focus: `love_focus(false)` comes, and `true` after.
- Apple wants a Restore Purchases button in every game that sells something.
  It may ask for the password, so call `restore()` only from that button.
- Only non-consumable products: bought once, owned for good. No coins, no
  subscriptions.
- `CLOVE_STORE=<mode>` in the environment is a pretend store, on desktop and in
  the Simulator, to build the shop and photograph it: `ok`, `owned`, `restore`
  (owned, but only `restore()` finds it), `cancel`, `pending` (approved a little
  later), `refund` (taken back a little later), `fail` and `offline`. A real
  iPhone ignores it.

### App lifecycle — iOS (`src/platform/lifecycle.c`)

A phone owns the app's life: the player switches away, the OS suspends the
app, and may kill it while suspended without another word. CLove calls, all
optional:

| Callback | When |
|---|---|
| `love_focus(false)` | the app is no longer in front: a call, the control centre, the app switcher, or on its way out. It is still drawn; pause the game. |
| `love_visible(false)` | it left the screen. **Save here** — it may never run again. |
| `love_visible(true)` | it is back on screen |
| `love_focus(true)` | and in front again |
| `love_lowmemory()` | the OS is short of memory: drop what you can rebuild (FH's collector runs right after) |
| `love_quit()` | the OS is ending the app (rare: iOS usually kills a suspended app without telling it). The return value is ignored — the app ends anyway. |

Leaving reads `focus(false)` `visible(false)`; coming back `visible(true)`
`focus(true)`; each change is reported once. Between `visible(false)` and
`visible(true)` nothing runs — no `love_update`, no `love_draw`, no GL (a
phone kills an app that draws in the background) — audio is paused where it
was and resumes from the same sample, and fingers that were down are
released. The first `dt` after coming back is one ordinary frame, not the
time away. A desktop never calls `love_visible` or `love_lowmemory`.

## Surviving an error — `pcall`

Until now any failure ended the game: a missing texture, a malformed level
file, a binding called with the wrong argument count — the process printed a
traceback and exited. That is right for a test and wrong for a game, which
would rather lose one level than the session.

`pcall(f [, args...])` is FH's protected call. It runs `f` and comes back
either way, and it works on **CLove's bindings too** — a binding that fails
is caught exactly like a script error:

```php
fn love_load() {
    let self = {};

    let r = pcall(love.graphics.newImage, "level3/bg.png");
    if (r.ok) {
        self.bg = r.value;
    } else {
        println("background missing, using the placeholder: " + r.error);
        self.bg = love.graphics.newImage("art/missing.png");
    }

    return self;
}
```

It always returns a map:

| Key | On success | On failure |
| --- | --- | --- |
| `ok` | `true` | `false` |
| `value` | what `f` returned | `null` |
| `error` | `null` | the message |
| `file`, `line`, `col` | absent | where it was raised |
| `traceback` | absent | the stack trace CLove would have printed before exiting |

To protect an expression rather than a call, wrap it in an anonymous
function: `pcall(fn() { return risky() + 1; })`. It nests, and there is no
`finally` — undo your own work after looking at `ok`.

Two places this earns its keep in a game:

- **Loading.** Level files, mods, user-supplied art and save games are all
  things that can be wrong through no fault of your code. `pcall` around the
  load lets you fall back instead of dying.
- **A live-reload loop.** `love.event.reload()` plus `pcall` around whatever
  the reloaded script does means a typo costs you a frame, not the session.

CLove itself does *not* wrap `love_update` / `love_draw` in a `pcall` — an
error in the game loop still ends the process with its traceback, which is
what you want while you are writing it. Wrap what you want protected.

`error(x)` takes any value, not only a string, so `error(404)` and
`error({"code": 404})` both work.

**A related change in the same FH release:** `+` between a string and `null`
now produces the word `"null"` rather than silently collapsing the whole
expression, and adding a string to something with no text form (an array, a
map) is an error raised *where it happens*. Both used to leave the register
holding whatever was in it before, so `"failed: " + err` — the first thing
anyone writes with `pcall` — evaluated to garbage and blamed a later line.

## Graphics — `src/fhapi/graphics*.c`

- **Drawing & transforms** (`graphics.c`): `love.graphics.draw`,
  `love.graphics.clear`, `love.graphics.push` / `love.graphics.pop`,
  `love.graphics.translate` / `rotate` / `scale` / `shear` / `origin` / `reset`.
- **Primitives** (`graphics_geometry.c`): `love.geometry.rectangle`, `circle`,
  `line`, `polygon`, `points`. `love.geometry.setLineWidth(w)` is in
  framebuffer pixels whatever the transform (glLineWidth's meaning). On iOS
  (OpenGL ES) a line wider than 1 is drawn as triangles with mitred joins;
  desktop core-profile GL draws every line 1 pixel wide whatever the width.
  Geometry always draws with its own plain-colour shader, not the one set
  with `love.graphics.setShader`.
- **Images** (`image.c`): `love.graphics.newImage(path | imagedata [, scale])`,
  `love.graphics.newImageData(w, h)`, `love.image.setPixel(d,x,y,r,g,b,a)`,
  `love.image.getPixel(d,x,y) -> [r,g,b,a]`, width/height/filter/wrap getters.
  An image keeps the pixels it was decoded from in memory beside its texture;
  `love.image.releasePixels(img)` frees them when the game only draws it
  (`getPixel`, `setPixel` and `save` on that image are an error afterwards).
  An image made from image data shares its pixels: edit the data, then
  `love.image.refresh(img, d)` puts them on the GPU (LÖVE's `replacePixels`).
  Unlike `replacePixels`, `refresh` resets the image's filter and wrap
  (linear, mipmaps off, clamp), so set them again after it: filter first,
  since `setFilter` and `setMipmapFilter` reset the wrap to clamp too.
- **Vector art** (`image.c`, `graphics/svg.c`): a `.svg` path given to
  `love.graphics.newImage()` is loaded as vector art - same function, same
  `love.graphics.draw()`, see the section below.
- **Quads** (`graphics_quad.c`): `love.graphics.newQuad(x,y,w,h,sw,sh)` (stores
  normalised coords), `love.quad.setViewport(q,x,y,w,h)`,
  `love.quad.getViewport(q) -> [x,y,w,h]`.
- **Text** (`graphics_font.c`, `graphics_bitmapfont.c`): `love.graphics.newFont`,
  `love.graphics.setFont` / `getFont`, `love.graphics.print(text, x, y, ...)`.
  `love.graphics.printf(text, x, y, limit [, align [, r, sx, sy, ...]])` wraps
  to `limit` pixels and aligns each line inside that width — `"left"`,
  `"center"`, `"right"`. It works with a bitmap font too.
  Metrics work without a font of your own: `love.font.getWidth(text)` and
  `love.font.getHeight()` measure with the default font, and
  `love.graphics.print` loads it on demand. Pass a font first
  (`love.font.getWidth(font, text)`) to measure with that one instead.
- **Saving an image**: `love.image.save(imageData, "out.png")` writes a PNG.
  `love.graphics.captureScreenshot(path)` writes the screen instead: what was
  last drawn on it, also while a canvas is bound, and in a hidden run
  (`CLOVE_HIDDEN=1`) the frame the window would have shown. Call it in
  `love_draw`, after drawing: once a frame is presented its contents are
  undefined (iOS discards them). On iOS a relative path is
  written to the app's Documents folder (the bundle the game runs from is
  read-only on a device), and `love.graphics.newImage` / `newImageData` with
  a relative path look there when the game has no such file, so a capture
  can be loaded back by the name it was taken with.
- **Mipmaps**: `love.image.setMipmapFilter(img, "linear" | "nearest", sharpness)`
  (or `null` to turn them off) builds the mip chain from the image as
  uploaded. (It used to draw the image black: the chain was built before
  its top level was set.)
- **Sprite batches** (`graphics_batch.c`): `newSpriteBatch` + `batch_add` /
  `batch_set` / `batch_bind` / `batch_unbind` / `batch_flush` / `batch_clear`.
- **Canvas / render-to-texture** (`graphics_canvas.c`): `love.graphics.newCanvas`,
  `love.graphics.setCanvas` (with no argument to go back to the screen), and
  `love.canvas.getWidth` / `getHeight` / `getDimensions`.
- **Shaders** (`graphics_shader.c`): `love.graphics.newShader(vertexSrc,
  fragmentSrc)` — either argument may be GLSL source or a path to a file
  holding it, and a fragment shader may be passed on its own. Uniforms are
  declared with LOVE's `extern` (it maps to `uniform`) and set with
  `love.shader.send(shader, name, value)`, which dispatches on the value:
  a number, a bool, an image, or an array -- a vector or a matrix as the
  uniform is declared (4 numbers are a `vec4` or a `mat2`; a uniform the
  shader does not use falls back to guessing by length: 2-3 vector, 4/9/16
  matrix). An integer uniform takes `love.shader.sendInteger`. The typed forms — `love.shader.sendFloat`,
  `sendInteger`, `sendBool`, `sendVector`, `sendMatrice`, `sendTexture` —
  are still there when you want to be explicit. `love.graphics.setShader`
  with `null` goes back to the default one. On iOS shaders are GLSL ES 3.00
  (float and int at highp in both stages): there is no implicit int -> float
  conversion, so write `1.0`, not `1`, where a float is meant -- desktop GLSL
  3.30 accepts both, ES refuses to compile the shader.
- **Meshes** (`graphics_mesh.c`).
- **Particle systems** (`graphics_particlesystem.c`) — see below.
- **Window** (`graphics_window.c`): `love.window.getWidth` / `getHeight` /
  `getDimensions`, `setTitle`, `setVsync`, `setIcon`, `getDisplayCount`, ...
  `love.window.getSafeArea()` -> `[x, y, w, h]`: the part of the window no
  system UI covers (a phone's notch / Dynamic Island and home indicator); the
  whole window on desktop.
  On desktop the window appears with the game's first frame: it is made
  hidden, `config.fh` and `love_load` size and place it unseen, and it is
  shown with the first frame drawn, at that size, so load assets in
  `love_load` without worrying about an empty window. Full screen asked for
  before the first frame (`c.window_fullscreen` / `c.window_fullscreentype`
  in `config.fh`, or `setFullscreen` in `love_load`) is applied as the window
  is shown, but `love_load` already gets the full-screen size from
  `love.window.getDimensions()` and `love.graphics.getWidth()` /
  `getHeight()`, and the first frame is drawn at it. On Windows that window
  too appears with its first frame, full screen. On macOS and Linux full
  screen comes after the show (an animated change of Space, the window
  manager), so such a window is shown just before its first frame is drawn
  and is black until then. `love.window.isVisible()` -> bool: whether the
  window is on screen, shown and not minimized; false in `love_load` on
  desktop, true from the first frame on -- and already in the first
  `love_draw` for a full-screen window on macOS and Linux. A hidden run
  (`CLOVE_HIDDEN`) answers what a window on screen would, as `hasFocus()`
  does, but its window is never shown, so it never goes full screen and
  keeps its windowed size. On iOS every size and pointer position is in
  pixels and `love.graphics.getDPIScale()` is pixels per point -- see
  `docs/IOS_PORT.md`. On iOS:
  - the window is the screen: `love.window.getDesktopDimension()` is the
    window size in pixels (2868 x 1320 on an iPhone 17 Pro Max in
    landscape), `setMode` / `setFullscreen` / `setPosition` change nothing;
  - the safe area is the same in both landscape orientations (iOS reports
    equal insets left and right, 62 points, wherever the Dynamic Island is),
    so a layout made in it survives a rotation unchanged;
  - `love.window.setVsync(true)` (the default) paces the loop to the
    display, 60 frames a second on an iPhone (120 on a ProMotion iPad, or on
    an iPhone whose Info.plist sets `CADisableMinimumFrameDurationOnPhone`);
    `false` runs unpaced. `CLOVE_SCREENSHOT` runs turn vsync off;
  - there is no MSAA (`CLOVE_IOS_MSAA=4` turns it on to try);
  - `window_icon` / `icon.png` are ignored: an app's icon is in its bundle.

  `CLOVE_GL_DEBUG=1` (any platform) prints the GL limits at start and every
  OpenGL error, with where it was found, at the end of each frame and after
  uploads. Off, nothing calls `glGetError`.

All of the above need the GL context (i.e. a window) and so only run inside a
real game, not headless.

## Particle systems — `src/graphics/particlesystem.c`

```fh
self.ps = love.graphics.newParticleSystem(spark, 512);  # texture, buffer size
love.particleSystem.setParticleLifetime(self.ps, 0.4, 1.2);
love.particleSystem.setEmissionRate(self.ps, 200);
love.particleSystem.setSpeed(self.ps, 40, 120);
love.particleSystem.setSpread(self.ps, 6.28);
love.particleSystem.setSizes(self.ps, [1.0, 0.6, 0.0]);        # over a life
love.particleSystem.setColors(self.ps, [1,1,0.5,1,  1,0.2,0,0]); # flat r,g,b,a
love.particleSystem.setLinearAcceleration(self.ps, 0, 200, 0, 400);
love.particleSystem.start(self.ps);
```

Then drive it and draw it like any other drawable:

```fh
fn love_update(dt) { love.particleSystem.update(self.ps, dt); }
fn love_draw()     { love.graphics.draw(self.ps, x, y); }
```

Emission, lifetime and shape:

- `start` / `stop` / `pause` / `reset`, and `isActive` / `isPaused` /
  `isStopped`. `emit(ps, n)` spawns `n` at once (only while active).
- `setEmissionRate` (particles per second), `setEmitterLifetime` (`-1` = never
  stops), `setParticleLifetime(min, max)`.
- `setPosition` teleports the emitter, `moveTo` moves it and interpolates the
  particles spawned during the step along the way — use `moveTo` for a trail.
- `setDirection` / `setSpread` (radians), `setSpeed(min, max)`,
  `setLinearAcceleration(xmin, ymin, xmax, ymax)`, `setLinearDamping`,
  `setRadialAcceleration` and `setTangentialAcceleration` (relative to where
  the particle was born).
- `setSizes([...])` and `setColors([r,g,b,a, ...])` are curves interpolated
  over each particle's life; `setSizeVariation` jitters the size curve.
  Colours are 0..1 floats and multiply the texture.
- `setRotation(min, max)`, `setSpin(start, end)`, `setSpinVariation`, and
  `setRelativeRotation(true)` to aim each particle along its velocity.
- `setOffset(x, y)` is the texture's origin — half the texture by default.
- `setQuads([q1, q2, ...])` animates through a sprite sheet over the life;
  `getQuads` hands back copies. The system owns its quads, so the script may
  drop them afterwards.
- `setTexture` / `getTexture`, `setBufferSize` (this discards the live
  particles), `getCount`, `setInsertMode("top" | "bottom" | "random")` for
  draw order, and `clone(ps)` for an independent copy.

`setEmissionArea(ps, mode, dx, dy [, angle [, directionRelativeToCenter]])`
picks where particles are born, relative to the emitter:

| mode | shape |
| --- | --- |
| `"none"` | all at the emitter (the default) |
| `"uniform"` | anywhere in the `2dx` x `2dy` box |
| `"normal"` | a gaussian blob with `dx`/`dy` as the deviations |
| `"ellipse"` | anywhere inside the oval inscribed in the box |
| `"borderellipse"` | on that oval's outline — a ring |
| `"borderrectangle"` | on the box's outline |

`angle` rotates the whole area, and `directionRelativeToCenter` aims each
particle away from the emitter instead of along `setDirection` — that plus
`"borderellipse"` is the usual explosion. `getEmissionArea` returns
`[mode, dx, dy, angle, relative]`. The older 4-argument
`setAreaSpread(ps, mode, dx, dy)` still works and leaves the angle and the
flag alone.

Differences from LOVE 11: colour and size curves are flat FH arrays rather
than tables of tables, and there is no cap of eight entries; `clone` takes
just the system and returns a new one.

## Tweening — `src/tween/tween.c`

```fh
let t = love.tween.new(0, 100, 1.5, "outBack");   # from, to, seconds, easing
love.tween.update(t, dt);                          # true once it is finished
let v = love.tween.get(t);
```

A tween carries a number **or an array of them**, and reports back in the
shape it was given — so a point, a colour or a rectangle is one tween, not
four:

```fh
let move = love.tween.new([x, y], [x2, y2], 0.8, "outCubic");
let fade = love.tween.new([255, 255, 255, 255], [255, 90, 60, 0], 1.2);
```

- `love.tween.new(from, to, duration [, easing [, delay]])`. The delay comes
  before the movement and counts toward the duration.
- `love.tween.then(t, to, duration [, easing [, delay]])` queues another leg
  and returns the tween, so a chain reads as one expression. The next leg
  starts from where the last one ended.
- `love.tween.update(t, dt)` advances it and returns `true` on the frame it
  finishes; `love.tween.isDone`, `love.tween.getProgress` (0..1 across the
  whole chain) and `love.tween.getDuration` ask without advancing.
- `love.tween.setLoops(t, n [, yoyo])` — `n` more passes, `-1` for forever.
  With `yoyo` every other pass runs backwards, retracing the chain rather
  than jumping to the far end.
- `love.tween.seek(t, 0..1)`, `love.tween.reset`, `love.tween.setPaused` /
  `isPaused`.
- `love.tween.ease(name, t)` is the curve on its own, for when you want the
  shape without a tween — a shader uniform, a camera shake, a bar that fills.
  `love.tween.getEasings()` lists the 31 names.

The easings are the usual Penner set: `linear`, then `in`/`out`/`inOut` of
`Quad`, `Cubic`, `Quart`, `Quint`, `Sine`, `Expo`, `Circ`, `Back`, `Elastic`
and `Bounce`. `Back` and `Elastic` deliberately leave 0..1 in the middle,
which is what makes them read as overshoot. Anything outside 0..1 going in is
clamped, so a caller that overshoots the duration cannot walk off the end of
a curve.

LOVE has no `love.tween` — this is CLove's, and it is deliberately small. See
`opt/examples/fh/tweens`.

## Gamepads — `src/joystick.c`

```fh
let ids = love.joystick.getJoysticks();          # connected ids, in the order they came
if (len(ids) > 0) {
    let id = ids[0];
    let x = love.joystick.getGamepadAxis(id, 0);  # left stick, -1..1
    if (love.joystick.isDown(id, "a")) { ... }    # the south button
}
fn love_joystickpressed(j) {                      # j = [id, button]
    if (j[1] == "a") { jump(j[0]); }
}
```

An id is SDL's instance id: an integer that starts at 1 and is never reused,
so a pad unplugged and plugged back in comes back with a new one. It is not an
index; `getJoysticks()` lists the ids that are connected now, in the order
they came, and `getCount()` how many. Pads plugged in before the game starts
are there already in `love_load`. Every call takes an id. Asking about one
that is not plugged in, or a number that is no id (`-1`, `1.5`, `2^40`), is a
script error rather than a crash, except `isConnected`, which answers `false`
— that is the question it is being asked. The rest: `getName`, `isGamepad`,
`isDown` (by name or number), `getAxis`, `getGamepadAxis`, `getAxisCount`,
`getButtonCount`, `getBallCount`, `getHatCount`, `getHat`, and the four below.

`love_joystickpressed(j)` / `love_joystickreleased(j)` get `j = [id, button]`.
For a gamepad (`isGamepad(id)`, a pad SDL has a mapping for) `button` is the
name of the gamepad button, once per press; for any other joystick it is the
raw button number. Unplugging a pad releases what it held, by the same name
or number.

Button names are SDL's: `"a"`, `"b"`, `"x"`, `"y"`, `"back"`, `"guide"`,
`"start"`, `"leftstick"`, `"rightstick"`, `"leftshoulder"`, `"rightshoulder"`,
`"dpup"`, `"dpdown"`, `"dpleft"`, `"dpright"`, `"misc1"`, `"paddle1"`..
`"paddle4"`, `"touchpad"`, `"misc2"`..`"misc6"` (a GameCube pad's trigger
clicks are `"misc3"` and `"misc4"`). `"a"`, `"b"`, `"x"`, `"y"` are
**positions** — the south, east, west and north face buttons — not what is
printed on them.
`isDown(id, name)` reads the gamepad button wherever the pad's mapping puts
it; `isDown(id, number)` reads the raw button.

- `love.joystick.getGamepadType(id)` — the kind of pad: `"ps3"`, `"ps4"`,
  `"ps5"`, `"xbox360"`, `"xboxone"` (Xbox One and Series), `"switchpro"`,
  `"joyconleft"`, `"joyconright"`, `"joyconpair"`, `"gamecube"`, `"steam"`,
  `"standard"` (a gamepad SDL knows no kind of), or `"unknown"` for a joystick
  that is not a gamepad.
- `love.joystick.getButtonLabel(id, button)` — what is printed on that
  button: `"a"`, `"b"`, `"x"`, `"y"`, `"cross"`, `"circle"`, `"square"`,
  `"triangle"`, or `"unknown"` (not a face button, or not a gamepad).
- `love.joystick.setVibration(id, low, high, seconds)` — rumble the
  low-frequency (heavy) and high-frequency (light) motors at 0..1 for
  `seconds`; `0` seconds stops it, and SDL stops any rumble after 65.535 s.
  Returns `true` if the pad took it; a pad with no motors says `false` to
  everything, a stop included. A new call replaces the one before.
- `love.joystick.hasVibration(id)` — whether SDL can rumble it at all.

**Drawing button prompts.** Ask for the label of the position the game uses
and draw that, rather than guessing from the type: the south button is
`"cross"` on a PlayStation pad, `"a"` on an Xbox pad and `"b"` on a Switch pad,
whose A is east.

```fh
let GLYPHS = {"cross": "✕", "circle": "○", "square": "□", "triangle": "△"};
fn prompt(id, button) {                       # prompt(id, "a") for "jump"
    let label = love.joystick.getButtonLabel(id, button);
    if (GLYPHS[label] != null) { return GLYPHS[label]; }  # PlayStation
    if (label != "unknown") { return string_upper(label); } # A B X Y
    return button;                            # start, dpup, a plain stick
}
```

Draw ✕○□△ as images or with a font that has them; the default font has no
glyph for them. A PlayStation prompt reads best in the shapes' own colours
(cross blue, circle red, square pink, triangle green), an Xbox one in A green,
B red, X blue, Y yellow, and a Nintendo one in a single colour.
`getGamepadType()` is for the rest of the picture: which pad to draw on a
CONTROLS page, "OPTIONS" or "MENU" for `"start"`.

`love.joystick.setVibration(id, 0.8, 0.3, 0.2)` is a stomp; `(1, 1, 0.4)`
a blast. Check `hasVibration(id)` before offering a rumble setting.

## Vector art (SVG) — `src/graphics/svg.c`

```fh
self.logo = love.graphics.newImage("logo.svg");   # nothing special
love.graphics.draw(self.logo, 100, 100, 0, 8, 8); # still sharp at 8x
```

`love.graphics.newImage()` recognises `.svg` files and loads them as vector
art: the drawing is kept around and rasterized on demand, so drawing the image
bigger (through `sx`/`sy`, or through `love.graphics.scale()`) re-rasterizes it
instead of magnifying pixels. Everything else — quads, filters, wrap, batches,
`love.image.getPixel` — keeps working on the pixels as usual.

- The image reports the size the drawing was **authored** at
  (`love.image.getWidth/getHeight/getDimensions`), not the size of the current
  rasterization, so layout code does not change when the resolution does.
- Re-rasterization is quantised to powers of two and capped at 4096 px on the
  longest side, so a growing sprite re-rasterizes a handful of times, not every
  frame.
- `love.graphics.newImage(path, scale)` pins the scale instead (`1` = the
  authored size, `2` = twice the resolution, ...): no automatic work at all.
- `love.image.setVectorScale(img, scale)` pins it later, `scale = 0` hands the
  image back to automatic; `love.image.getVectorScale(img)` reads it back and
  `love.image.isVector(img)` says whether the image is vector art at all.
- Sprite batches, meshes and particle systems draw the texture the image
  currently holds — pin a scale with `newImage(path, scale)` when a vector
  image feeds one of those.
- `love.image.getPixel` reads the rasterization made when the image was loaded,
  not the one currently on the GPU.
- Editing the pixels of a vector image (`love.image.refresh` with plain image
  data) turns it into an ordinary raster image, as you would expect.

### Inkscape

Save as **Plain SVG** or **Inkscape SVG** — both load; Inkscape's extra
attributes are ignored. The renderer is nanosvg, which covers paths, shapes,
groups, transforms, strokes (dashes, caps, joins), solid fills, gradients,
opacity and clip paths, but **not**:

- `<text>` — pick the text and use *Path → Object to Path* before saving.
- masks and filters (blur, drop shadow) — flatten them in Inkscape
  (*Filters → ... → apply*, or *Edit → Make a Bitmap Copy* for effects you
  cannot flatten).
- `<use>` — *Edit → Clone → Unlink Clone* turns those into real shapes.
- embedded or linked bitmaps (`<image>`) — export those as PNG and draw them
  as a separate image.

`clip-path` is supported, including `clipPathUnits="objectBoundingBox"`,
intersection of nested `<g clip-path>` levels, and a clip path defined after
the shapes that use it. Two deliberate departures from the spec: a `clip-path`
pointing at an id that does not exist leaves the shape **unclipped** rather
than hiding it, and `clip-path` on a `<clipPath>` itself is ignored.

### Files that came through cairo

An `.svg` produced by cairo — a PDF, EPS or AI file converted to SVG, or
Inkscape's *Save a Copy* through its cairo backend — needs the clip path
support above to render at all correctly, because cairo never fills the real
outline of a gradient shape. It emits a **rectangle** covering the gradient and
puts the actual outline in a `<clipPath>`:

```xml
<g clip-path="url(#clip-0)">
  <path fill="url(#linear-pattern-0)" d="M 0 0 L 400 0 L 400 200 L 0 200 Z"/>
</g>
```

Two things follow. Re-saving such a file from Inkscape does **not** undo this —
Inkscape imports the clipped groups and writes them back unchanged, so Plain
SVG and Inkscape SVG look identical to the renderer. And cairo writes every
colour as a fractional percentage (`rgb(76.861572%, 89.4104%, 41.175842%)`),
which older nanosvg releases could not parse and turned into flat grey.

To see whether a file uses the trick: `grep -c '<g clip-path' file.svg`.

Sizes are read as CSS pixels at 96 dpi, which is exactly Inkscape's user unit,
so a document sized in mm (Inkscape's default) comes out at the size the
document properties show.

Runnable example: `opt/examples/fh/vector_art` (the same drawing pinned at 1x
next to the automatic one, zooming in and out).

## Audio — `src/fhapi/audio.c`

`love.audio.getDuration(src)`, `love.audio.tell(src)` and
`love.audio.seek(src, seconds)` are all in seconds. They work for both static
and streaming sources. `tell` is what is heard, also across the loop point of
a looping stream. Seeking a stream tears the queue down and re-decodes from the
new point, so it is not free — a rhythm game should seek once and then read
`tell`, not seek every frame. It lands on the sample asked for.

A stream that is stopped, or has played to its end, is back at the start, and
`play` plays it again. `isPlaying` is true until the end is heard. One that ran
dry in a long hitch carries on from where it fell silent.

**Limiter.** Sounds that add up to more than full scale are turned down
together while they do, instead of clipping; a mix that fits is not changed.
On by default, 2.9 ms of delay: `love.audio.setLimiterEnabled(bool)`,
`love.audio.isLimiterEnabled()`. `love.audio.getPeaks()` -> `[mixed, output]`
is the loudest sample since the last call, before and after the limiter, 1
being full scale: `mixed` above 1 says how far over a game's mix goes.

**Mono sources are 3 dB down in the middle, on purpose.** They are panned at
constant power: 0.707 per speaker straight ahead, 1 in one speaker at the side.
Stereo sources are not panned and play at 1. OpenAL Soft, and so LÖVE, has a
centred mono source at 0.596 (-4.5 dB), so CLove is already the louder one, and
0 dB would make a sound dip as it moves to the side. A sound that should play
at full level and never moves can be a stereo file.

`love.audio.newSource(path, "static" | "stream")` then `love.audio.play`,
`pause`, `resume`, `stop`. Vorbis (.ogg) and Wav are supported; streaming is for
.ogg. (mojoAL/OpenAL over SDL.)

## Input — `src/fhapi/{keyboard,mouse,joystick}.c`

Gamepads have their own section above. For the rest, the thing worth
remembering is that polling and events are different tools:
`love.keyboard.isDown("left")` answers *is it held now*, which is right for
movement and wrong for a toggle; `love_keypressed(key)` fires once per press.
And the input callbacks do **not** receive `love_load`'s state — they take
only their own arguments — so anything they touch has to live in a
module-level map. See `opt/examples/fh/input`.

Poll state with `love.keyboard.isDown(key)`, `love.mouse.getX/getY`,
`love.mouse.isDown(button)`, `love.touch.getTouches()`, `love.joystick.*`, or
react via the callbacks above. On iOS a hardware keyboard (the Mac's, in the
Simulator) reaches `love_keypressed` as on desktop; touches are above.

## Math — `src/fhapi/math.c`

`love.math.triangulate(points)` ear-clips a flat `[x, y, x, y, ...]` outline
into an array of triangles, each `[x,y, x,y, x,y]`. `love.geometry.polygon`
uses it internally, so a script needs it only when it wants the triangles
themselves — to hand them to Box2D, which takes convex shapes only, or to
build a mesh. The outline has to be simple: ear clipping cannot detect a
self-crossing one in general, so a bowtie comes back wrong rather than as an
error.

`love.math.noise(x [, y, z, w])` — simplex noise in [-1, 1], 1–4 dimensions.
(General arithmetic, arrays, maps, closures, strings come from the FH language
itself — see the FH docs under `src/3rdparty/FH`.)

FH's own standard library can also be written with a dot: `math.sin(x)`,
`math.floor(x)`, `string.split(s, ",")`, `string.format(...)`, `os.time()`,
`json.parse(text)`, `io.open(path)`, and `io.tar.open(path)` for the
`io_tar_*` family. Each is the same function as its flat name
(`math.sin == math_sin`), so either spelling works and both can be mixed. The
`gc_*` functions stay flat, because `gc` is itself a function. A namespaced
call looks the function up in a map each time. In a per-frame hot loop, copy
it to a local first (`let sin = math.sin;`), which costs the same as
`math_sin`. A local variable named `string` or `os` hides the namespace inside
its scope.

## Physics (Box2D) — `src/fhapi/physics.c`

LÖVE's `love.physics` on Box2D 3.x. Everything you pass or get back is in
**pixels and radians**; `love.physics.setMeter(px)` sets how many pixels make a
Box2D metre (30 by default, as in LÖVE), and the bindings convert both ways.

```fh
fn love_load() {
    g_world = love.physics.newWorld(0, 900);          # gravity in px/s^2
    love.world.setCallbacks(g_world, "on_hit", null); # function *names*

    let ground = love.physics.newBody(g_world, 400, 580, "static");
    love.physics.newFixture(ground, love.physics.newRectangleShape(800, 40), 1);

    let ball = love.physics.newBody(g_world, 400, 100, "dynamic");
    let f = love.physics.newFixture(ball, love.physics.newCircleShape(20), 1);
    love.fixture.setRestitution(f, 0.6);
    return {};
}

fn on_hit(a, b, contact) { println("bump"); }

fn love_update(dt, self) { love.world.update(g_world, 1.0 / 60.0); }
```

The object model is LÖVE's: a **World** holds **Bodies**, a Body carries
**Fixtures**, and a Fixture pairs a Body with a reusable **Shape**. **Joints**
connect two bodies. A child holds its parent alive, so — exactly as in LÖVE —
a body the script stops referencing is eventually collected and leaves the
world; keep your bodies in a variable.

- **Module:** `love.physics.setMeter` / `getMeter`, `newWorld(gx, gy [, sleep])`,
  `newBody(world, x, y [, "static"|"dynamic"|"kinematic"])`,
  `newCircleShape([x, y,] r)`, `newRectangleShape(w, h)` or
  `(x, y, w, h [, angle])`, `newPolygonShape(x1, y1, ... )` (3–8 points, loose
  numbers or one array), `newEdgeShape(x1, y1, x2, y2)`,
  `newChainShape(loop, x1, y1, ...)`,
  `newFixture(body, shape [, density [, sensor]])` (`sensor` is CLove's, see below).
- **Joints:** `newDistanceJoint`, `newRevoluteJoint`, `newPrismaticJoint`,
  `newWheelJoint`, `newWeldJoint`, `newMotorJoint`, `newMouseJoint`,
  `newFrictionJoint`, `newRopeJoint` — LÖVE's argument order.
- **World:** `update(world, dt [, subSteps])`, `setGravity` / `getGravity`,
  `setSleepingAllowed` / `isSleepingAllowed`, `getBodyCount` / `getBodies`,
  `getJointCount` / `getJoints`, `setCallbacks` / `getCallbacks`,
  `rayCast(x1,y1,x2,y2) -> [[fixture,x,y,nx,ny,fraction], ...]`,
  `rayCastClosest(...) -> [fixture,x,y,nx,ny,fraction]` or `null`,
  `queryBoundingBox(x1,y1,x2,y2) -> [fixture, ...]`, `destroy`, `isDestroyed`.
- **Body:** position (`getX`, `getY`, `getPosition`, `setPosition`,
  `setTransform`), `getAngle` / `setAngle`, velocities, `applyForce(fx, fy [, x,
  y])`, `applyLinearImpulse`, `applyTorque`, `applyAngularImpulse`, `getMass`,
  `getInertia`, `getMassData`, `resetMassData`, damping, `getGravityScale`,
  `setFixedRotation`, `setBullet`, `setAwake`, `setActive`, `getType` /
  `setType`, the local/world point and vector conversions, `getFixtures`,
  `getJoints`, `getWorld`, `get/setUserData`, `destroy`, `isDestroyed`.
- **Fixture:** density, friction, restitution, `isSensor`, the filter
  (`setCategory` / `getCategory` / `setMask` / `getMask` / `setGroupIndex`,
  `get/setFilterData`), `testPoint`, `rayCast`, `getBoundingBox`,
  `getMassData`, `getShape`, `getBody`, `get/setUserData`, `destroy`,
  `isDestroyed`.
- **Shape:** `getType` (`"circle"`, `"polygon"`, `"edge"`, `"chain"`),
  `getRadius`, `getPoint` (circle centre), `getPoints`, `getChildCount`.
- **Joint:** `getType`, `getBodies`, `getAnchors`, `getReactionForce`,
  `getReactionTorque`, `getCollideConnected`, `destroy`, `isDestroyed`, plus
  per-kind methods under `love.distancejoint.*`, `love.revolutejoint.*`,
  `love.prismaticjoint.*`, `love.wheeljoint.*`, `love.weldjoint.*`,
  `love.mousejoint.*`, `love.motorjoint.*`, `love.frictionjoint.*` and
  `love.ropejoint.*` (also as methods: `joint:setLength(...)`).
- **Contact** (the third argument to a collision callback):
  `getNormal`, `getPositions`, `getFriction`, `getRestitution`, `isTouching`,
  `getFixtures`.

A collision callback is handed fixtures and nothing else, so put whatever
identifies the object in `body:setUserData()` and `fixture:setUserData()` when
you build the body. For a level authored in the editor that is the entity's
`id`, which is what turns a contact back into something the scene package can
look up (`opt/packages/editor/world.fh`).

Where this differs from LÖVE 11, and why:

- **Callbacks are function names**, not function values: FH can only call a
  global function by name from C. `love.world.setCallbacks(world, begin, end)`
  takes two names or `null`; only begin/end contact exist, because Box2D 3
  reports contacts as events collected during the step and has no post-solve
  event of LÖVE's shape. They are dispatched right after `world:update()`.
- **No gear or pulley joints** — Box2D 3 dropped them. Friction and rope
  joints are built from the motor and distance joints, but behave as LÖVE's do
  and still report `"friction"` / `"rope"` from `joint:getType()`.
- **User data is a number or a string** (or `null`), not an arbitrary value:
  FH gives C no way to keep a script value alive across a garbage collection.
- **A sensor is made, not switched on.** Box2D 3 fixes whether a shape is a
  sensor when it is created, so pass `true` as `newFixture`'s fourth argument:
  `love.physics.newFixture(body, shape, 1, true)`. `fixture:setSensor()` can
  only confirm what a fixture already is, and errors on a change. A chain
  cannot be a sensor. A sensor never collides and, in Box2D 3, raises no
  `beginContact`/`endContact` either: overlap events are a separate stream
  CLove does not dispatch yet, so test overlap with `queryBoundingBox` or
  your own bounds check for now (`tests/fh/test_physics_sensor.fh`).
- **Multiple return values come back as an array**, like everywhere else in
  CLove: `let g = love.world.getGravity(w); let gx = g[0];`.

Runnable example: `opt/examples/fh/physics` (a heap of falling shapes you can
drag around with a mouse joint).

## Path finding (A*) — `src/fhapi/nav.c`

CLove's own A* (`src/nav/nav.c`, plain C99): a **grid** of cells or a **graph**
of 3D points joined by **directed** links, searched in slices. LÖVE has no
`love.nav`. Every function is `love.nav.*`, and grids, graphs and
queries take their methods from `love.nav`, so `grid:setBlocked(x, y, true)` is
`love.nav.setBlocked(grid, x, y, true)`. Indices are zero-based.

```fh
let floor = love.nav.newGrid(64, 64);            # newGrid(w, h, true): diagonals
floor:setBlocked(10, 8, true);
floor:setCellCost(11, 8, 4);                     # stepping into it costs 4
let walk = floor:request(2, 8, 30, 8);           # start x, y, goal x, y
if (walk:step(500) == "found") {                 # expand at most 500 nodes now
    let cells = walk:getPath();                  # [[2, 8], ..., [30, 8]]
}

let decks = love.nav.newGraph([[0, 0, 0], [4, 0, 0], [4, 3, 1]],
                              [[0, 1], [1, 0], [1, 2, 6]]);   # 1 -> 2 one way, cost 6
let climb = decks:request(0, 2);
love.nav.update(2000);       # every pending query shares 2000 expansions
```

- **Grids:** `newGrid(w, h [, diagonal])`, `getWidth`, `getHeight`,
  `getNodeCount`, `setBlocked(grid, x, y, b)` / `isBlocked(grid, x, y)`,
  `setCellCost(grid, x, y, cost)` / `getCellCost`. A step costs the cell it
  enters (`sqrt(2)` times that diagonally); a diagonal never cuts past a blocked
  cell. Heuristic: Manhattan, or octile with diagonals, scaled by the cheapest
  cell.
- **Graphs:** `newGraph(nodes, links)` with nodes `[x, y]` or `[x, y, z]` and
  links `[from, to]` (costs its length) or `[from, to, cost]`; a two-way
  connection is two links. `getNode(graph, id)` -> `[x, y, z]`,
  `getNodeCount`, `getLinkCount`, `setBlocked(graph, node, b)` / `isBlocked`,
  `setLinkEnabled(graph, from, to, b)` / `isLinkEnabled` (`null`: no such link),
  `setLinkCost(graph, from, to, cost)` (`null` puts it back to its length) /
  `getLinkCost`. Heuristic: Euclidean while every link costs at least its
  length, none (`"zero"`) once one costs less.
- **Queries:** `request(grid, sx, sy, gx, gy)` or `request(graph, start, goal)`;
  `step(query, budget)` expands at most `budget` nodes and returns the state:
  `"pending"`, `"found"`, `"unreachable"`, `"invalidated"` (the map changed
  while it was pending) or `"cancelled"`. `getState`, `getPath` (`[[x, y], ...]`
  or `[node, ...]`, both ends included; `null` unless found), `getCost`,
  `getExpansions`, `cancel` (true if it was pending), `getMap`.
  `getRevision(map)` moves on every real change; `getRevision(query)` is the one
  the query started on, so a found path can tell it is stale.
  `getHeuristic(map or query)`.
- **One budget for all:** `update(budget)` spreads `budget` expansions over
  every pending query, round robin, and returns what it spent;
  `getPendingCount()`.

Details worth knowing:

- start == goal is found at once with a one-node path; a blocked start or goal
  is unreachable at once.
- Ties break on f, then h, then node id: the same path every run, and the same
  path, cost and expansion count however a query is sliced.
- **A query keeps its map alive**, and `getMap()` is the map you made. A query
  you stop referencing is collected and drops out of `update()`'s queue.
- `getPath()` makes its arrays once and returns the same array after that:
  copy it before you change it.
- Bad arguments are script errors (catchable with `pcall`): wrong handles, cells
  or nodes off the map, numbers that are not finite or not whole, costs outside
  (0, 1e9], invalid links, budgets below 1, wrong argument counts.

The editor's Navigation tool authors blocked cells and routes on a level, and
the scene package reads them back (`scene.nav_area()`, `nav_blocked_cells()`,
`nav_route(name)`, `nav_routes()`, `nav_diagonal()`). See
`docs/astar/README.md`.

## 2D editor and scene package — `opt/packages/editor`, `opt/packages/scene`

The 2D level editor is an FH package a game switches on and off (F1 in
`opt/examples/fh/game`); `opt/examples/fh/editor` hosts it on its own. A game
reads what it saved with the scene package, which makes no engine calls and
runs headless. Both READMEs are the reference:
[editor](opt/packages/editor/README.md), [scene](opt/packages/scene/README.md).

```fh
include "packages/editor/editor.fh"
include "packages/scene/scene.fh"

let HOST = { "game": null };    # input callbacks get no state map

fn love_load() {
    let g = { "ed": editor_new({ "scene": "level1.json" }) };
    g.scene = Scene(editor_document(g.ed));   # the live document, no file
    HOST.game = g;
    return g;
}
fn love_keypressed(k) {
    if (k[0] == "f1" && !k[2]) { editor_toggle(HOST.game.ed); return 0; }
    editor_keypressed(k);
}
```

**Global headroom.** FH compiles every global initializer of a program —
the packages' and the game's — into one function whose constant pool holds
255 values, names included (a `let NAME = 3;` costs two). The editor and the
scene package together declare only `EDITOR_INPUT` and a few `EDITOR_*` maps,
which leaves a host room for more than 100 globals of its own
(`tests/fh/test_editor_headroom.fh`). Keep package code that way: a tunable is a
field of one map per module built by a function, or a function of its own; a
literal table is a function that builds it. Every function has the same
255-constant ceiling, so split a map that grows large.

## Filesystem — `src/fhapi/filesystem.c`

PHYSFS-backed; reads see both the game's source (archive or directory) and the
save directory, writes go to the save directory only.

- **Read/write:** `love.filesystem.read(name)`, `write(name, data)`,
  `append(name, data)`, `exists(name)`, `remove(name)`,
  `rename(old, new)`. `read` of a file that does not exist is an error that
  names the file, which `pcall` catches; to load a save that may not be there
  yet, ask `exists(name)` first.
- **Directories:** `love.filesystem.mkDir(name)`, `isDir(name)`,
  `isSymLink(name)`, `enumerate(path) -> [names]` (list a directory's
  contents; requires `setIdentity` to have been called first).
- **Metadata:** `love.filesystem.getInfo(path) -> [type, size, modtime,
  accesstime, createtime]` (`type` is `"file"`, `"directory"`, `"symlink"` or
  `"other"`; returns `false` if the path doesn't exist), `love.filesystem.state(name [, mode])`
  (`mode` is one of `"e"` exists, `"x"` executable, `"w"` writable, `"r"`
  readable, `"rw"`/`"wr"` both; defaults to `"e"`).
- **Source & identity:** `love.filesystem.setSource(path)` / `getSource()`
  set/get the directory or archive CLove reads the game from;
  `love.filesystem.setIdentity(name)` picks the save directory (under the
  OS's per-user app-data location) and `love.filesystem.getSaveDirectory([company, project])`
  returns its full path — call `setIdentity` before any write, `mkDir`, or
  `enumerate` call. `love.filesystem.getUsrDir()` returns the platform user
  directory. **`love.filesystem.getCurrentDirectory()` does not return the
  current directory** despite the name -- it answers PhysFS's base directory,
  which is where the executable lives. For the directory the game was launched
  from, and against which its relative paths resolve, use
  `love.filesystem.getWorkingDirectory()`.

### The save directory

Name it in `config.fh` and write with plain names; the files land in the
platform's per-app data directory:

```php
fn love_config(c) {
    c.game_version = "1.0.0";          # optional, for local error reports
    c.identity = "stuckinthebox";      # the folder
    c.organization = "MyStudio";       # optional, groups your games
}

# anywhere in the game:
love.filesystem.write("save.json", json_stringify(state));
if (love.filesystem.exists("save.json")) {      # not on the first run
    let s = love.filesystem.read("save.json");
}
let dir = love.filesystem.getSaveDirectory();   # where that is, trailing /
```

On an unhandled FH error, look in this folder for `clove-error.log`.
The two previous entries are `clove-error.1.log` and `clove-error.2.log`.
Each records UTC, the game version (or window title), engine revision,
platform and the original message with the traceback when FH supplies one.
A failure before configuration uses the default names and may lack the
version. Exported engine sources need `-DCLOVE_ENGINE_COMMIT=<git-sha>`
when configuring CMake. Missing metadata is marked unknown. Nothing is sent.
An unavailable folder leaves the terminal and error screen working as before.
After configuration, CLove writes `1` in `clove-running` and, at shutdown,
`0`. The file itself stays. A leftover `1` adds one warning to the same log
at the next start. Another open instance is ignored. Going into the
background writes `0` before the OS can terminate a suspended game. Returning starts
it again. Test on macOS or Linux with a `-DCLOVE_TEST_INPUT=ON` build and
`python3 -B tests/script_log/check.py path/to/clove`.

`love.filesystem.getSaveDirectory()` with no arguments is
`SDL_GetPrefPath(organization, identity)` — `"CLove"` and `"myGame"` when
`config.fh` names neither, which is what it has always returned. With two
arguments it is that path for any pair, as before. Setting `c.identity` or
`c.organization` also makes that directory the one `love.filesystem.write`
and friends write to and read from (ahead of the game's own files, so a saved
file shadows a shipped default of the same name).

| | Where saves go |
|---|---|
| macOS | `~/Library/Application Support/<organization>/<identity>/` |
| Windows | `%APPDATA%\<organization>\<identity>\` |
| Linux | `~/.local/share/<organization>/<identity>/` |
| iOS | `<app container>/Library/Application Support/<organization>/<identity>/` |

**iOS:** the game itself sits inside the app bundle, which a phone does not
let the app write (the Simulator does, so a game that writes next to itself
works there and fails on a device). So on iOS the engine sets up the save
directory before `main.fh` runs whether or not `config.fh` names it, and
`love.filesystem.setIdentity(name)` means `c.identity = name` there. Paths you
open yourself with `io_open` must go under `love.filesystem.getSaveDirectory()`
too. Without `c.identity` a desktop game still has no write directory until
it calls `setIdentity`, exactly as before.

### Browsing outside PhysFS

Everything above goes through PhysFS, so it only ever sees the mounted source
and save directories. A tool -- a level editor picking an image, say -- has to
walk the actual machine, and these three do not go through PhysFS at all:

| Call | Returns |
| --- | --- |
| `love.filesystem.list(path)` | `[{ "name": string, "dir": bool }, ...]` for a real directory. Directories come first, then names, case-insensitively -- the order a file picker wants. `"."` and `".."` are left out. A directory that cannot be read (missing, no permission) gives `null` rather than raising, so a browser can show it empty and let the user walk back out. |
| `love.filesystem.getWorkingDirectory()` | The process's working directory, which is where CLove loaded `main.fh` from. |
| `love.filesystem.getHomeDirectory()` | The user's home directory, or `null`. Unlike `getUsrDir()` this needs no `setIdentity`. |

Image loading takes absolute paths too — `love.graphics.newImage` reaches the
file through `stdio`, not PhysFS — so a path chosen this way loads as it is.
`opt/packages/editor/browser.fh` is a complete picker built on these.

## Timer — `src/fhapi/timer.c`

`love.timer.getTime`, `getDelta`, `getFPS`, `getAverageDelta`,
`love.timer.sleep(ms)`. `sleep` takes milliseconds (a fraction is cut off);
a negative count sleeps 0 ms, as in LOVE, so `sleep(budget - spent)` in a
frame limiter is safe when a frame ran long. No count, an infinite or NaN one,
or one past 2^32 - 1 is a script error.

## UI — `src/fhapi/ui.c`

An immediate-mode GUI (microui): windows, panels, buttons, checkboxes, sliders,
textboxes, labels, tree nodes, popups and a row/column layout system
(`love.ui.begin` / `love.ui.end`, `love.ui.button`, `love.ui.slider`, ...).
Build a UI between `love.ui.begin()` and `love.ui.end()`; the engine draws it
after `love_draw`, so anything you draw yourself sits underneath.

A few widgets need their return value read the right way:

| Call | Returns |
| --- | --- |
| `love.ui.button(label, opt)` | `true` on the frame it was clicked. |
| `love.ui.checkbox(label, state, id)` | `true` on the frame it was clicked — the script keeps the state and flips it. |
| `love.ui.slider(value, low, high, step, [id], [opt], [decimals])` | The edited value, so `x = love.ui.slider(x, ...)` is the usual form. |
| `love.ui.number(value, step, [id], [opt], [decimals])` | The edited value, same as the slider but with no fixed range — drag to change, click to type. What an inspector wants for coordinates and sizes. |
| `love.ui.pushId(key)` / `love.ui.popId()` | Nothing. microui hashes a widget's *label* into its id, so two list rows showing the same text are the same widget; wrap each row in a push/pop of something unique (an entity id, a loop index) to keep them apart. |
| `love.ui.textbox(id, [seed_text], [opt])` | `[res, text]`. microui owns the buffer, keyed by `id`, so what the user types survives between frames; `seed_text` fills it the first time that id is seen. Compare `res` against `love.ui.res_state("submit")` / `"change"`. `love.ui.clear_textbox([id])` empties one box, or all of them when called with no argument. |

`decimals` is how many digits the value is shown with, 0 to 6, defaulting to
microui's own 2 — pass 0 for a field that holds a whole number, like a grid
step, so it does not read "20.00". It is a digit count rather than a printf
format on purpose: a format string coming from a script is a footgun.

The `id` on a check box, a slider, a number field and a text box is not
optional decoration: microui derives a widget's identity from the *address* of
the value it is handed, and every one of these bindings hands it the same stack
slot. Two widgets sharing an id also share one hover and one focus slot, and
what that looks like is a control that only responds when it happens to be the
last one drawn. Give each one a number of its own.

`opt` values come from `love.ui.opt("noclose" / "noframe" / "notitle" /
"noresize" / "popup" / "autosize" / "nointeract" / "noscroll" / "expanded" /
"closed")` and `love.ui.align("center" / "right")`; `nointeract` is what a
greyed-out control is made of — the widget draws but never hovers, focuses or
fires;
they are microui's `MU_OPT_*` bits and combine by addition. Passing `notitle +
noresize` to `love.ui.begin_window` turns a window into a fixed panel — see
`opt/examples/fh/editor` for a docked-panel layout, and `opt/examples/fh/ui`
for the plain widget gallery.

Three more calls exist for the awkward corners of microui's state:

| Call | What it answers |
| --- | --- |
| `love.ui.mouse_over()` | Whether the pointer is over any window, panel or popup. A game drawing its own viewport underneath floating UI asks this before acting on a click, so a press meant for a window does not also land in the scene. |
| `love.ui.capturesKeyboard()` | Whether microui is taking keystrokes — a text box being typed into, or any control being dragged. Ask this before acting on a bare-key shortcut, or typing a name fires every shortcut the name happens to contain. |
| `love.ui.hovered()` | Whether the pointer is over the widget just built — ask straight after one and it answers for that one. microui keeps the hovered id and the last-built id, so this is all a tooltip needs; the alternative is keeping a table of rectangles in step by hand. |
| `love.ui.setWindowRect(name, x, y, w, h)` | Moves or resizes a window microui has already seen. `love.ui.begin_window`'s rect applies only the first time — which is what makes a window stay where it was dragged, and what otherwise stops a script moving one. |
| `love.ui.bringToFront(name)` | Raises a window above the others. Root containers draw in zindex order and microui only raises one when it is clicked, so anything that must stay on top says so every frame. |
| `love.ui.popup_open(name)` | Whether that popup is on screen. `love.ui.begin_popup` still answers true on the frame the popup is being dismissed, so it cannot tell you this by itself. Call it from the window that opened the popup — the name is hashed against the id stack. |
| `love.ui.setWindowOpen(name, open)` | Re-opens a window microui's own close button has latched shut. Once that button is pressed the container's open flag is 0 and `love.ui.begin_window` answers false for good. |

Two limits worth knowing: a window's rect is only applied the first time
microui sees that window (there is no binding to move a live one afterwards),
and a popup opened with `love.ui.open_popup` can only be dismissed by clicking
outside it.

**Every widget, layout and draw call needs a container.** `love.ui.rect`,
`love.ui.control_text`, `love.ui.text`, the layout calls and all the widgets
read the top of one of microui's stacks, and only `love.ui.begin_window`,
`love.ui.begin_panel` and `love.ui.begin_popup` push onto them. Calling one at
top level — from `love_draw`, say, to put a label next to the cursor — used to
abort the process on an assertion inside microui; it now raises an ordinary
script error, but the call still does nothing. Draw outside the UI with
`love.geometry.*` and `love.graphics.print` instead.

## Transforms and the scissor

`love.graphics.setScissor(x, y, w, h)` passes its rectangle straight to
`glScissor`, whose origin is the **bottom** left of the window — every other
drawing call in CLove measures from the top left. To clip a region `top` pixels
down from the top, pass `y = window_height - top - h`.

`love.graphics.translate()`, `love.graphics.rotate()`, `love.graphics.scale()`
and `love.graphics.shear()` all compose into the current matrix, as in LÖVE:
`translate(x, y); scale(s, s);` draws the scaled picture at `(x, y)`.
`love.graphics.push()`, `pop()` and `origin()` save, restore and reset the
whole matrix, rotation and scale included (`src/graphics/matrixstack.c`;
`tests/fh/test_graphics_2d_render.fh` checks it). Until PR #27, `scale()` and
`rotate()` were absolute setters that threw an earlier `translate()` away, so
older code may scale first and then translate by the offset divided by the
scale, as the editor's camera does. That order still draws the same picture.

## Asynchronous loading — `src/fhapi/asset.c`

Decoding a PNG is pure CPU work on a file: it needs no GPU and no reason to
happen between two frames. `love.graphics.newImage()` does it anyway, on the
thread that is drawing — a 1536×1536 texture measures about 8 ms here, so
eight of them is four dropped frames and a level's worth is a visible freeze.

`love.asset` hands the decode to a pool of worker threads and gives you a job
handle back immediately.

| Call | What it does |
| --- | --- |
| `love.asset.loadImage(path)` → job | Queues a raster image. Returns at once (microseconds). |
| `love.asset.status(job)` → string | `"pending"`, `"ready"`, `"failed"`, or `"unknown"` (never issued, or already taken). |
| `love.asset.take(job)` → Image | Uploads the decoded pixels and hands back an ordinary Image. The job is then gone. |
| `love.asset.pending()` → number | How many jobs are still queued or running. |

```fh
fn love_load() {
    let self = {"job": love.asset.loadImage("level/bg.png"), "bg": null};
    return self;                       # the frame is not delayed at all
}

fn love_update(dt, self) {
    if (self.job != 0 && love.asset.status(self.job) == "ready") {
        self.bg = love.asset.take(self.job);
        self.job = 0;
    }
}
```

Things worth knowing:

- **`take()` is the only part on your thread**, because a GL context belongs
  to one thread. It is the cheap half — but a texture upload is not free, so
  when many jobs land at once, spend a fixed slice of the frame taking them
  and leave the rest for the next one. `opt/examples/fh/async` does exactly
  that, in six lines.
- **`take()` on a job that is not ready is an error**, not a wait — check
  `love.asset.status()` first. So is taking one twice: after a `take()` the
  handle reads `"unknown"`.
- **A failed job stays `"failed"`** until you take it, and `love.asset.take()`
  then raises an error naming the file. A missing path fails the same way a
  missing path fails in `love.graphics.newImage()`, only later.
- **Vector art is refused.** `love.asset.loadImage("x.svg")` raises an error:
  `src/graphics/svg.c` keeps one shared `NSVGrasterizer`, so two workers
  rasterizing at once would corrupt it — and an SVG measures about a
  millisecond, so there is nothing to win. Load `.svg` with
  `love.graphics.newImage()`.
- **The pool sizes itself** from `love.system.getProcessorCount()` minus one
  (at most eight), so the frame still gets a core.
- **Audio is not in this yet.** A streaming source already decodes as it
  plays, which is the same idea by another route; a static source still loads
  on the main thread.
- Shutting the game down with jobs in flight is fine: the workers are joined
  and anything nobody collected is freed.

## Networking — FH's `net_*` (`src/3rdparty/FH/src/net`)

Games for a few friends: one player **hosts**, the others **join**. The
functions belong to the FH language, not to `love.*`, and are documented in
full in section 2.10 of `src/3rdparty/FH/docs/doc.mkd`. The short version:

```php
let host = net_host({"port": 45200, "players": 4, "protocol": 1});
let me = net_client({"address": "192.168.1.20", "port": 45200, "protocol": 1});

fn love_update(dt, self) {
    let e = self.session:poll();          # until it says null, every frame
    while (e != null) {
        if (e.type == "connect") { ... }          # e.peer
        elif (e.type == "disconnect") { ... }     # e.peer, e.reason, e.code
        elif (e.type == "data") { ... }           # e.peer, e.channel, e.packet
        e = self.session:poll();
    }
}
```

- **Sessions:** `net_host(options)`, `net_client(options)`, then
  `session:poll()`, `:send(peer, channel, packet [, reliable])`,
  `:broadcast(channel, packet [, reliable])`, `:disconnect(peer [, code])`,
  `:close()`, `:state()`, `:id()`, `:port()`, `:peers()`, `:stats(peer)`
  (ping, loss, address) and `:simulate({delay, jitter, loss})` for a bad
  network on purpose. On a host the friends are peers 1, 2, 3; for a client the
  host is peer 0.
- **Packets:** `net_packet_new()`, `:write_bits(value, bits)`,
  `:write_number(value, bits, steps, min)`, `:write_bool`, `:write_float`,
  `:write_string`, the matching `:read_*`, `:is_bad()`, `:size()`, `:reset()`.
- **Snapshots:** `net_schema_new(fields)` describes a kind of thing,
  `net_history_new(schema)` remembers what was sent, and
  `history:write(packet, list, tick, confirmed)` /
  `history:read(packet, items)` send a list as the changes since the snapshot
  the other side has. 200 creatures of which 60 move cost about 280 bytes.

Things to know:

- A **reliable** packet arrives, in order, however long it takes; use it for
  what must not be lost. An unreliable one is sent once; use it for what the
  next packet replaces anyway (positions). Keep unreliable packets under 1204
  bytes.
- **A wrong argument is an error; wrong data from the network never is.** Reads
  past the end give 0 and `packet:is_bad()`, an unusable snapshot gives `null`.
  Check numbers that came over the network before using them as an index.
- **The engine serves the connections once per frame**, after `love_update`. A
  script that is busy (loading a level) and does not poll for a while stays
  connected. If the whole frame stops (a dragged window on Windows), nothing
  is served, and after `timeout` seconds (10 by default) the others give up.
- Count game time in **ticks** of your own, not in `dt` or
  `love.timer.getTime()` (a 32-bit float of whole milliseconds).
- Nothing is encrypted, and it does not get through home routers by itself:
  over the internet the host forwards the UDP port, or everybody uses a private
  network. `net_local_addresses()` gives the address to tell a friend at home.
- `net_is_supported()` is false in a build without it (the web).

`opt/examples/fh/net` is a complete small program: `Host(world)` and
`Client(world)` with the same four methods, fixed ticks, snapshots and drawing
the others a tenth of a second in the past.

## System — `src/fhapi/system.c`

`love.system.getOS()` (`"macOS"`, `"Windows"`, `"Linux"`, `"iOS"`, ... —
SDL's name), `love.system.getProcessorCount()`,
`love.system.getClipboardText()` / `setClipboardText(text)`, and
`love.system.getPowerInfo()` → `[state, seconds, percent]` (SDL's words;
`seconds` and `percent` are `-1` when the platform will not say).

`love.system.share(path[, x, y, w, h])` brings up the iOS share sheet for a
file the game wrote, a PNG or an MP4, and is `true` when the sheet is coming.
Desktop answers `false`: offer something else there, such as naming the folder.
The path is one in the save directory, one `love.graphics.captureScreenshot()`
wrote, or an absolute one. `x, y, w, h` is the button that was pressed, in
window pixels: an iPad's popover points at it. The game goes on running behind
the sheet, and what the player chose is not reported. `build_ios.sh
--photos-text "Saves your finished work to your photos."` is needed for "Save
Image" to be in the sheet.

`love.system.openURL(url)` hands a web page to the player's browser, or an
`https://apps.apple.com/...` page to the App Store, and is `true` when the
system took it. Only `https://` addresses: anything else is an error. The game
loses the focus, so it pauses. A hidden run (`CLOVE_HIDDEN=1`) opens nothing,
prints the address and answers `true`, so a test can press the button.

`src/system.c` was compiled behind `#ifdef USE_LUA`, so this module existed
on the Lua side and simply was not built for FH.

## System / misc — `src/fhapi/love.c`

`love.getVersion() -> [major, minor, revision, codename]`.

FH's `json_stringify(value, [pretty])` (also `json.stringify`) takes an optional second argument:
`true` switches from the compact single line to indented output, which is what
you want for anything a human or a diff tool reads. Note that microui works in
`float`, so a number that has been through a slider or a number field comes
back as `0.40000000596046448` — quantise before storing it (see `round_to()`
in `opt/packages/editor/const.fh`).

## Configuration (`config.fh`) — `src/fhapi/config.c`

If present, `config.fh` must define `love_config(c)`; it's called once before
the window exists, and CLove reads whichever of the following keys are set on
`c` (all optional):

| Key | Type | Effect |
| --- | --- | --- |
| `window_title` | string | Sets the window title. |
| `window_width`, `window_height` | number | Sets the window size (each defaults to the other's current value if only one is given). |
| `window_min_width`, `window_min_height` | number | Sets the window's minimum size. |
| `window_max_width`, `window_max_height` | number | Sets the window's maximum size. |
| `window_x`, `window_y` | number | Sets the window's screen position. |
| `window_bordless` | bool | Removes the window border/decorations. |
| `window_resizable` | bool | Allows the user to resize the window. |
| `window_vsync` | bool | Enables/disables vsync. |
| `window_destroy` | bool | If true, destroys the window immediately (`graphics_shutdown()`) — for running headless. |
| `window_icon` | string (path) | Loads and sets the window icon. |
| `window_fullscreen` | bool | Toggles fullscreen (uses the `"fullscreen"` type when true). |
| `window_fullscreentype` | string | Enables fullscreen with a specific type (passed through to the platform). |
| `version` | string | Expected CLove version; if it doesn't match the running version, a warning is logged (the game still runs). |
| `identity` | string | The save directory's folder name (one plain name, no `/`); see "The save directory". Also makes it the write directory. |
| `organization` | string | Optional parent folder of `identity`, default `"CLove"`. |
| `orientation` | string | iOS: the ways the picture may stand. `"landscape"` (default), `"portrait"`, or `"any"` (turns with the phone). `build_ios.sh` reads this line for the app's Info.plist, so write it as a plain string, or pass `--orientation`. With `"any"`, lay the screen out from `love.graphics.getWidth/Height` and `love.window.getSafeArea()` again in `love_resize(w, h)`. Nothing changes on desktop: give the window a tall `window_width`/`window_height` to try a portrait game there; any other value is a script error everywhere. |
| `audio_category` | string | iOS: how the game's sound gets along with Silent mode and the player's own music. `"mix"` (default): plays in Silent mode, other audio plays on at its own volume. `"solo"`: plays in Silent mode, other audio stops. `"ambient"`: Silent mode mutes the game, other audio plays on. `"soloambient"`: Silent mode mutes the game, other audio stops. Any other value is an error; elsewhere a valid one changes nothing. An `SDL_AUDIO_CATEGORY` environment variable wins. See docs/IOS_PORT.md 2.8. |

There is no separate `config.fh`-level default object — any key you don't set
is simply left at the engine's built-in default.

---

When in doubt about an exact signature or argument order, read the binding in
`src/fhapi/<module>.c`: most binding functions validate their arguments up
front, so `fh_set_error("Expected ...")` / `"Illegal parameter, expected ..."`
messages usually double as a spec — but treat that as guidance, not a
guarantee, since some functions accept variable argument counts by design
and a few may not validate everything.

### Editing text documents

`love.filesystem.saveDocument(path, originalText, nextText)` replaces an existing
text document via a sibling temporary file and an atomic rename. Read the
original with `love.filesystem.read(path)` and pass those exact bytes back.
Use `pcall` and update your baseline only on success. A stale snapshot, invalid
path, missing file or failed write raises an FH error. This detects external
edits before replacement and does not provide multiwriter locking.

By default the target is the project working directory. In a packaged app,
call `love.filesystem.setIdentity("Aurelia", "CLove")` first and create target
subdirectories with `love.filesystem.mkDir`. This mounts the app preferences
directory above the bundle. The original one-argument form keeps its home
directory semantics. Use relative paths underneath the chosen root.
