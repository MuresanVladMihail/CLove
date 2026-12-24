<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/brand/logo/clove-logo-dark-1024.png">
  <img src="docs/brand/logo/clove-logo-light-1024.png" alt="CLove" width="420">
</picture>

CLove
=====
CLove is a simple, easy to learn and use 2D game framework tested on
Mac/Linux/Windows/Web, made in C with OpenGL. Games are scripted in
[FH](https://github.com/MuresanVladMihail/FH) — a fast scripting language built for CLove —
or in Lua.

## Aurelia · Station 07

[![A Riveter firing at a tracked Porter on the quay below Aurelia’s parent planet](opt/data/station-07.jpg)](opt/examples/fh/aurelia/README.md)

*Captured in CLove on an Apple M4, in the F9 combat yard.* Follow the forklifts
as they deliver parts, drive the six-wheel hauler into the station or edit a
robot’s route and watch it run. FH scripts control the mission and editor.
The optional desktop renderer loads GLB models and the C engine runs Box3D.

[Run Station 07 and see controls](opt/examples/fh/aurelia/README.md) ·
[Follow a repair in pictures](docs/shift/README.md) ·
[3D development guide](.agents/skills/clove-3d/SKILL.md)

## Stuck in the Box

<p align="center">
  <img src="opt/data/stuck-in-the-box.gif?raw=true" width="640" alt="A courier fighting a crowd of zombies in box 12 of Stuck in the Box">
</p>

*Box 12, played by the game's own bot, captured in CLove on a Mac.* A
single-screen arcade game in development: a courier sealed inside a shipping
box full of zombies. Each box states a goal, and every run is drawn from its
own seed. The whole game, its bot included, is written in FH; its menus and
banners move on CLove's tweens, and it plays with keys, mouse, touch or a
gamepad.

<p align="center">
  <img src="opt/data/stuck-in-the-box-desert.png?raw=true" width="32%" alt="Box 4 in the desert, on sandstone tiles">
  <img src="opt/data/stuck-in-the-box-ship.png?raw=true" width="32%" alt="Box 8 on a ship that leans with the sea">
  <img src="opt/data/stuck-in-the-box-space.png?raw=true" width="32%" alt="A box in deep space, with Earth below">
</p>
<p align="center"><sub>The desert, a ship at sea and deep space: each world has its own tile set.</sub></p>

## 2D examples and scripting

The bundled FH interpreter (vendored under `src/3rdparty/FH`) ships with a
register-based VM, separate integer/float types, fused loop opcodes, an
adaptive garbage collector and a small-object allocator — on the bundled
benchmarks it outruns Lua 5.4, Python and Ruby. Scripts call the engine
as `love.graphics.draw(...)`, or as a method on what it returns
(`image:draw(x, y)`), and FH's own library as `math.sin(...)` or
`math_sin(...)`, two spellings of the same function.

There is a level editor, a particle system, Box2D 3 physics, tweening, SVG
that stays sharp as you scale it, image loading on worker threads, and a
`pcall` that lets a game survive a bad level file instead of closing on the
player. The three examples below are included in [`opt/examples/fh`](opt/examples/fh).

<p align="center">
  <a href="#complete-programs"><img src="opt/data/example_sunset.png?raw=true" width="32%" alt="A sunset drawn from shapes"></a>
  <a href="#complete-programs"><img src="opt/data/example_bounce.png?raw=true" width="32%" alt="A hundred balls on two ramps, with Box2D"></a>
  <a href="#complete-programs"><img src="opt/data/example_sunflower.png?raw=true" width="32%" alt="1500 seeds at the golden angle"></a>
</p>
<p align="center"><sub>Three complete programs of 37 to 54 lines each, with their code <a href="#complete-programs">below</a>.</sub></p>

### Orbit for FH

[Orbit](https://github.com/MuresanVladMihail/Orbit) brings sprites, animation, input, groups,
fixed steps and 3D models into one FH package. It has its own repository; CLove carries
[a copy](opt/packages/orbit/README.md) at a pinned commit, with [the reference](opt/packages/orbit/REFERENCE.md).
The [offline guide](opt/packages/orbit/index.html)
pairs each runnable example with a screenshot and a short code sample.
The [scripting guide](SKILLS.md) covers the `love.*` API and native methods.
Run `tools/check.sh` for the interpreter, rendering and game integration tests.

Download
========
The [Releases page](https://github.com/MuresanVladMihail/CLove/releases) has
ready-made programs for Windows, macOS (Apple Silicon and Intel) and Linux
(amd64 and arm64). They need OpenGL 3.3. Unpack one and run `clove` from the
folder of your game, as [below](#running-a-game). They have the 2D engine; for
3D scenes, build with `-DCLOVE_3D=ON`. They are not signed: on macOS run
`xattr -d com.apple.quarantine clove` first, and on Windows choose
"More info", then "Run anyway".

How to build
============

On Linux and OS X:
- Download and install cmake, gcc, g++ (optional git). On OSX you can install these using brew.
- Go inside CLove/ and call `./build_linux.sh` or `./build_osx.sh`
- On Debian and Ubuntu, install the X11, OpenGL and ALSA headers. This is what
  CI installs on Ubuntu 24.04; SDL3 and the rest are built from `src/3rdparty`:
  ```
  sudo apt-get install xorg-dev libgl1-mesa-dev libglu1-mesa-dev libasound2-dev
  ```
- On Redhat: mesa-libGL mesa-libGL-devel and stable/devel versions of mesa glu
- To run, the built `clove` needs OpenGL from `libGL.so.1` alone (Debian and
  Ubuntu: `libgl1`), which every desktop Linux with OpenGL has, and the C
  library: not GLVND's `libOpenGL.so.0`, nor X11's libraries, which SDL opens
  itself. `sh tests/linux_libs/check.sh build/clove` checks it.

On Windows:
- Download and install mingw and let the setup configure the path for you.
  Open up the CMD and type gcc; if you get an error then type:
  `setx PATH "%PATH%;C:\MinGW\bin;"` — that command will add the bin folder to the path.
  After that check if you got gcc & g++ installed.
- Download and install CMake and let the setup configure the path for you.
- Make a new directory called build inside CLove and call:
  `cmake ../ -DCMAKE_C_COMPILER:PATH=C:/MinGW/bin/gcc.exe -DCMAKE_CXX_COMPILER:PATH=C:/MinGW/bin/g++.exe`.
  If this command does not work then go in C:\Program Files\CMake\bin and open up
  cmake-gui.exe. Tell it where CLove is and where you want to build the project.
  Also do not forget to use a custom compiler that is set to GCC as C compiler and
  G++ as the C++ compiler. After that use the make command and that's it (if you
  get errors that make does not exist then paste this into the CMD terminal:
  `copy c:\MinGW\bin\mingw32-make.exe c:\MinGW\bin\make.exe`)
- Download DX SDK 2010 only if you get errors from SDL when building:
  http://www.microsoft.com/en-us/download/details.aspx?id=6812
- SDL3, FreeType, audio (MojoAL) and the MinGW runtime are built and linked
  statically into `clove.exe`, so there are no `.dll` files to copy next to it
  after building.
- Or cross-compile `clove.exe` from Linux with MinGW-w64 (`apt install mingw-w64`
  on Ubuntu):
  `cmake -S . -B build-win -DCMAKE_TOOLCHAIN_FILE=mingw-w64.toolchain.cmake -DCMAKE_BUILD_TYPE=Release`,
  then `cmake --build build-win --target clove`. CI runs this build before a release.

For Web:
- Install emscripten (1.38.15, commit 7a0e27441eda6cb0e3f1210e6837cae4b080ab4c) and add it to your path.
- Run `./build_web.sh`. When it's done you will have "clove.bc" and other files.
  The .bc file is used for linking with your C/C++ programs, the rest is used for Lua.
- For testing you have the following options:
  1. Copy the generated files into /var/www/html/ and run localhost (you must have apache2 installed)
  2. Open a terminal and run: `python3 -m http.server`. Run index.html and go to localhost:8000

NOTE:
CLove might work with other versions of emscripten but I haven't tested!
Inside the build scripts you can disable/enable Lua and Physfs.
When you want to release a project you must modify build_web.sh to preload your files.

Running a game
==============
Run `clove` from the directory that contains your `main.fh` (and optionally
`config.fh`), or pass a packaged game: `clove mygame.love`. See `opt/examples/fh`
for ready-to-run FH examples and `opt/examples/lua` for the Lua ones.

## Testing

```sh
./tests/run_tests.sh   # every case in tests/fh, run through the real engine
tools/check.sh         # a separate test build, the cases, the SDL input fixture and the API bench
```
`tests/run_tests.sh` exits with 0 only if every case passes. `tools/check.sh`
uses a build of its own with an SDL input injector, so the injector never
reaches a shipped binary.

GitHub Actions runs on every push and pull request. One job runs FH's own
test suite under ASan and UBSan. Another runs `tools/check.sh` on Ubuntu with
software OpenGL. `tests/README.md` explains how the cases are written.

Features
========
- Scripting languages: FH and Lua
- The FH API as `love.graphics.draw`, with the module functions also
  available as methods on resources (`image:draw(x, y)`).
- Can be used as a shared or static library.
- Native C support.
- Easy to learn and use api.
- Cross platform (Linux, MacOS, Web and Windows).
- Custom package format.
- Powerful Batch system.
- Powerful Particle system.
- Image loading and drawing.
- Vector art (SVG, e.g. straight out of Inkscape) loaded and drawn like any
  other image, re-rasterized as it is scaled up so it stays sharp.
- Image creation from scratch or from a template & save (png, bmp, tga).
- Meshes.
- Render To Texture (canvas) system.
- Sound loading and playing (Vorbis and Wav).
- Streaming support for Vorbis files.
- Primitive drawing.
- UI module.
- Filesystem functions.
- OpenGL 3.3 core (OpenGL ES 2.0 on the web build).
- Networking for games with a few friends, on every desktop system: one
  player hosts, the others join (UDP, IPv4 and IPv6, on ENet). It is part of
  the FH language (`net_host`, `net_client`, packets packed to the bit, lists
  sent as changes only), and the engine keeps the connections alive every
  frame. See `opt/examples/fh/net`. (The older `src/net/net.c`, blocking TCP
  for the Lua backend, is unchanged.)
- Powerful font loading and drawing using batch system.
- Support for image fonts.
- Keyboard, mouse and joystick support.
- Tweening: 31 easings, chaining, looping and yoyo.
- Physics: Box2D 3.1.1 behind LÖVE-shaped bindings.
- Asynchronous image loading on a worker thread pool.
- Error handling: `pcall` in scripts, and an error screen for the player.

Examples
--------

FH:

The state returned by `love_load` is passed back to `love_update` and
`love_draw`. Callbacks like `love_keypressed`, `love_focus` or `love_quit`
are optional — define only the ones you need.

The engine API has one spelling, `love.graphics.draw(...)`. A resource also
takes its module's functions as methods, so `image:draw(x, y)` is
`love.graphics.draw(image, x, y)`. In a hot loop, copy the function into a
local first (`let draw = love.graphics.draw;`): a call through the local is
one call, while writing `love.graphics.draw` looks the name up in two maps
every time.

~~~php
# Example of drawing an image
fn love_load() {
    return {"image": love.graphics.newImage("image.png")};
}

fn love_draw(self) {
    love.graphics.draw(self.image, 200, 200);
    self.image:draw(20, 20, 0, 0.25, 0.25);   # the same function, as a method
}

fn main() {}
~~~

~~~php
# Example of drawing some primitives
fn love_draw() {
    love.geometry.rectangle("fill", 100, 100, 32, 16);
    love.geometry.rectangle("line", 200, 200, 32, 32);
    love.geometry.circle("fill", 270, 200, 32, 16);
    love.geometry.circle("line", 300, 100, 32, 8);
}

fn main() {}
~~~

~~~php
# Example of playing music
fn love_load() {
    let music = love.audio.newSource("music.ogg", "stream");
    music:play();
    return {"music": music};
}

fn main() {}
~~~

Lua:

~~~lua
-- Example of drawing an image
local image = love.graphics.newImage("image.png")

function love.draw()
    love.graphics.draw(image, 200, 200)
end
~~~

~~~lua
-- Example of drawing some primitives
function love.draw()
    love.graphics.rectangle("fill", 100, 100, 32, 16)
    love.graphics.rectangle("line", 200, 200, 32, 32)
    love.graphics.circle("fill", 270, 200, 32, 16)
    love.graphics.circle("line", 300, 100, 32, 8)
end
~~~

~~~lua
-- Example of playing music
local ogg_music = love.audio.newSource("music.ogg")
function love.load()
    ogg_music:play()
end
~~~

### Complete programs

Each of these is a whole program in [`opt/examples/fh`](opt/examples/fh), and
the picture under it is one of its frames, taken by `tools/make_screenshots.sh`.

#### A sunset from shapes — [`sunset`](opt/examples/fh/sunset)

Sky bands, stars, a sun and two ridges, all from `love.geometry`.

~~~php
# A sunset drawn only from shapes: bands of sky, stars, a sun and two ridges.
#
#   cd opt/examples/fh/sunset && ../../../../build/clove

let W = 800;
let H = 600;

fn love_load() {
	love.graphics.setFont(love.graphics.newFont(28));
	math.randomseed(7);
	let stars = [];
	for (let i = 0; i < 160; i++) {
		append(stars, math.random(0, W));
		append(stars, math.random(0, 280));
	}
	return {"stars": stars, "t": 0.0};
}

fn love_update(dt, self) {
	self.t = self.t + dt;
	if (love.keyboard.isDown("escape")) { love.event.quit(); }
}

fn ridge_y(x, base, height, phase) {
	return base - height * math.abs(math.sin(x * 0.009 + phase)) - 14 * math.sin(x * 0.07 + phase);
}

# One convex quad per step, so the fill never has to handle a concave outline.
fn ridge(base, height, phase) {
	for (let x = 0; x < W; x = x + 16) {
		love.geometry.polygon("fill", [x, H, x, ridge_y(x, base, height, phase),
			x + 16, ridge_y(x + 16, base, height, phase), x + 16, H]);
	}
}

fn love_draw(self) {
	for (let i = 0; i < 19; i++) {          # navy at the top, orange at the horizon
		let k = i / 18;
		love.graphics.setColor(24 + 226 * k, 22 + 128 * k, 72 + 18 * k);
		love.geometry.rectangle("fill", 0, i * 32, W, 33);
	}
	love.graphics.setColor(255, 250, 235);
	love.geometry.points(self.stars);
	love.graphics.setColor(255, 200, 112);
	love.geometry.circle("fill", 540, 350 + 8 * math.sin(self.t), 84, 64);
	love.graphics.setColor(104, 56, 96);
	ridge(440, 140, 0.0);
	love.graphics.setColor(42, 26, 54);
	ridge(510, 84, 2.1);
	love.graphics.setColor(255, 238, 220);
	love.graphics.print("A sunset, drawn from shapes", 24, 20);
}

fn main() {}
~~~

![A sunset drawn from shapes](opt/data/example_sunset.png?raw=true "opt/examples/fh/sunset")

#### A hundred balls on two ramps — [`bounce`](opt/examples/fh/bounce)

Box2D through `love.physics`. Bodies, fixtures and the world are objects, so
`fixture:setRestitution(0.3)` and `world:update(dt)` work as methods.

~~~php
# A hundred balls poured onto two ramps. Box2D moves them; bodies, fixtures and
# the world are objects, so their functions can be called as methods.
#
#   cd opt/examples/fh/bounce && ../../../../build/clove

let COLOURS = [[255, 118, 92], [255, 196, 84], [102, 204, 255], [150, 230, 140]];

fn wall(world, x, y, w, h, angle) {
	let body = love.physics.newBody(world, x, y, "static");
	body:setAngle(angle);
	love.physics.newFixture(body, love.physics.newRectangleShape(w, h), 1);
	return {"body": body, "w": w, "h": h};
}

fn love_load() {
	math.randomseed(3);
	let world = love.physics.newWorld(0, 900);
	let walls = [wall(world, 270, 230, 460, 16, 0.3), wall(world, 560, 400, 460, 16, -0.3),
		wall(world, 400, 592, 800, 16, 0), wall(world, 8, 430, 16, 340, 0),
		wall(world, 792, 400, 16, 400, 0)];
	let balls = [];
	for (let i = 0; i < 100; i++) {
		let body = love.physics.newBody(world, 90 + math.random(0, 100), 0 - i * 16, "dynamic");
		let fixture = love.physics.newFixture(body, love.physics.newCircleShape(10), 1);
		fixture:setRestitution(0.3);
		append(balls, {"body": body, "colour": COLOURS[i % 4]});
	}
	return {"world": world, "walls": walls, "balls": balls};
}

fn love_update(dt, self) {
	self.world:update(1.0 / 60.0);
	if (love.keyboard.isDown("escape")) { love.event.quit(); }
}

fn love_draw(self) {
	love.graphics.setBackgroundColor(18, 20, 28);
	love.graphics.setColor(84, 92, 112);
	for (let i = 0; i < len(self.walls); i++) {
		let w = self.walls[i];
		love.geometry.rectangle("fill", w.body:getX(), w.body:getY(), w.w, w.h,
			w.body:getAngle(), 1, 1, w.w / 2, w.h / 2);
	}
	for (let i = 0; i < len(self.balls); i++) {
		let b = self.balls[i];
		love.graphics.setColor(b.colour[0], b.colour[1], b.colour[2]);
		love.geometry.circle("fill", b.body:getX(), b.body:getY(), 10, 24);
	}
}

fn main() {}
~~~

![A hundred balls poured onto two ramps](opt/data/example_bounce.png?raw=true "opt/examples/fh/bounce")

#### A sunflower head — [`sunflower`](opt/examples/fh/sunflower)

1500 seeds, each turned by the golden angle from the one before, redrawn every
frame. The functions are copied into locals before the loop, so each call in
it is one plain call instead of a lookup in the `love` maps.

~~~php
# A sunflower head: 1500 seeds, each turned by the golden angle from the one
# before, redrawn every frame as the head slowly spins.
#
#   cd opt/examples/fh/sunflower && ../../../../build/clove

let SEEDS = 1500;
let GOLDEN = 2.39996;

fn love_load() {
	return {"t": 0.0};
}

fn love_update(dt, self) {
	self.t = self.t + dt;
	if (love.keyboard.isDown("escape")) { love.event.quit(); }
}

fn love_draw(self) {
	love.graphics.setBackgroundColor(10, 10, 18);
	# Copied into locals, these are called as cheaply as math_sin and
	# love.geometry.circle. Writing love.geometry.circle(...) in the loop would
	# look the function up in a map on every call (see tests/bench_api).
	let sin = math.sin;
	let cos = math.cos;
	let sqrt = math.sqrt;
	let colour = love.graphics.setColor;
	let circle = love.geometry.circle;
	for (let i = 1; i <= SEEDS; i++) {
		let k = i / SEEDS;
		let a = i * GOLDEN + self.t * 0.15;
		let r = sqrt(i) * 7.2;
		colour(255 * k, 110 + 110 * sin(i * 0.02 + self.t), 230 - 190 * k);
		circle("fill", 400 + r * cos(a), 300 + r * sin(a), 1.5 + 3.5 * k, 12);
	}
}

fn main() {}
~~~

![1500 seeds at the golden angle](opt/data/example_sunflower.png?raw=true "opt/examples/fh/sunflower")

Editor support
--------------

Install the [FH editor package](src/3rdparty/FH/tools) for your editor first.
CLove provides additional highlighting for `love.*` calls, resource methods and Orbit.

- **Sublime Text** uses [the CLove package](tools/Sublime/CLove/README.md)
  for syntax, completions, config keys and a build command.
- **VS Code and Cursor** use the [CLove grammar injection](tools/VSCode/clove).
  Install the FH VSIX followed by the CLove VSIX.
- **Vim** loads [fh.vim](tools/vim/after/syntax/fh.vim) from
  `~/.vim/after/syntax/` after the FH syntax file.

Contact
-------

1. GitHub issues: https://github.com/MuresanVladMihail/CLove/issues
1. Email: muresanvladmihail@gmail.com

What it looks like
------------------

Every picture here is one of the examples in [`opt/examples/fh`](opt/examples/fh),
taken by `tools/make_screenshots.sh` so they can be remade rather than left to
go stale. Run any of them with two commands:

```sh
cd opt/examples/fh/particles
../../../../build/clove
```

### The editor — [`opt/examples/fh/editor`](opt/examples/fh/editor)

A 2D level editor written in FH on top of [`opt/packages/editor`](opt/packages/editor):
hierarchy, inspector, undo/redo, physics bodies and fixtures, tile maps painted
from a spritesheet, JSON scenes, and a console.
[`opt/examples/fh/game`](opt/examples/fh/game) embeds it behind F1 and reloads
the level live. For a top-down game, `editor_new()` takes a levels folder, the
gravity and cell size a new level starts with, and snapping to the tile cells;
spawn points and trigger areas are markers and regions, and named tiles say
what a cell means — see the
[package README](opt/packages/editor/README.md#hosting-it-in-a-game-folder).

![The CLove editor](opt/data/example_editor.png?raw=true "opt/examples/fh/editor")

### Particles — [`particles`](opt/examples/fh/particles)

![Particle system](opt/data/example_particles.png?raw=true "opt/examples/fh/particles")

### Physics — [`physics`](opt/examples/fh/physics)

Box2D 3.1.1 through `love.physics`: a world, bodies, fixtures and a mouse joint
to drag them with. [`joints`](opt/examples/fh/joints) covers every joint kind.

![Box2D physics](opt/data/example_physics.png?raw=true "opt/examples/fh/physics")

### Vector art — [`vector_art`](opt/examples/fh/vector_art)

An `.svg` loads like any other image and is re-rasterized as it is drawn
bigger, so it stays sharp. On the left the same drawing pinned to one
resolution, for comparison.

![SVG re-rasterized as it scales](opt/data/example_vector_art.png?raw=true "opt/examples/fh/vector_art")

### Shaders — [`shaders`](opt/examples/fh/shaders)

GLSL through LÖVE's `position`/`effect` pair, with `extern` uniforms.

![GLSL shaders](opt/data/example_shaders.png?raw=true "opt/examples/fh/shaders")

### Tweening — [`tweens`](opt/examples/fh/tweens)

`love.tween` is CLove's own — LÖVE has no equivalent. All 31 easings drawn as
curves, plus chaining, delays, looping and yoyo.

![All 31 easings](opt/data/example_tweens.png?raw=true "opt/examples/fh/tweens")

### UI — [`ui`](opt/examples/fh/ui)

The microui widget set: windows, buttons, sliders, tree nodes and popups.

![The UI module](opt/data/example_ui.png?raw=true "opt/examples/fh/ui")

### Meshes and noise — [`mesh`](opt/examples/fh/mesh), [`noise`](opt/examples/fh/noise)

![Textured mesh](opt/data/example_mesh.png?raw=true "opt/examples/fh/mesh")
![Simplex noise](opt/data/example_noise.png?raw=true "opt/examples/fh/noise")

### When a game breaks

A script error used to print a traceback to a terminal the player very likely
does not have open, and the window would just disappear. Now it lands here —
the message, where it happened, the whole call stack, and a key to copy it all
so it can be pasted into a bug report.

![The CLove error screen](opt/data/error_screen.png?raw=true "the error screen")

Scripts can catch failures themselves with `pcall`, which works on CLove's own
bindings too:

~~~php
let r = pcall(love.graphics.newImage, "level3/bg.png");
if (r.ok) { self.bg = r.value; }
else      { self.bg = love.graphics.newImage("art/missing.png"); }
~~~

Set `error_screen = false` in `config.fh` for a game that would rather draw its
own, or set `CLOVE_NO_ERROR_SCREEN=1` in the environment (the test runner does).

### Elsewhere

CLove on the web build, on Linux and on OS X:

![Web](opt/data/1.png?raw=true "Web")
![Linux](opt/data/2.png?raw=true "Linux")
![Os X](opt/data/3.png?raw=true "Os X")

### Path finding

`love.nav` is CLove's own A*, in portable C: a 2D grid of cells or a 3D graph of
points joined by one-way or two-way links, searched a few hundred nodes a frame
if you like, with one budget shared by every pending search. The editor's
Navigation tool marks blocked cells and routes on a level and previews the path
between their waypoints. [docs/astar/README.md](docs/astar/README.md) has the
API, the editor side and the numbers.

```php
let floor = love.nav.newGrid(64, 64);
floor:setBlocked(10, 8, true);
let walk = floor:request(2, 8, 30, 8);
if (walk:step(500) == "found") { let cells = walk:getPath(); }
```

![Navigation in the editor](opt/data/editor_navigation.png?raw=true "Navigation in the editor")

Contributors
------------
1. MasterGeek


License
-------

CLove comes with two licenses which you can choose from:

Copyright © 2015 - 2026 Mureșan Vlad Mihail

Contact Info muresanvladmihail@gmail.com

Permission is granted to anyone to use this software for any purpose, including commercial applications, and to alter it and redistribute it freely, subject to the following restrictions:

The origin of this software must not be misrepresented; you must not claim that you wrote the original software. Shall you use this software in a product, an acknowledgment and the contact info(if there is any) of the author(s) must be placed in the product documentation.

This notice may not be removed or altered from any source distribution.

THE SOFTWARE IS PROVIDED “AS IS”, WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE, TITLE AND NON-INFRINGEMENT. IN NO EVENT SHALL THE COPYRIGHT HOLDERS OR ANYONE DISTRIBUTING THE SOFTWARE BE LIABLE FOR ANY DAMAGES OR OTHER LIABILITY, WHETHER IN CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

OR: 

Copyright © 2015 - 2026 Mureșan Vlad Mihail

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
