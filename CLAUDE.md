# CLAUDE.md

Read [AGENTS.md](AGENTS.md) first for project rules and approval gates. [SKILLS.md](SKILLS.md) covers the FH namespaces and Orbit. [PROGRES.md](docs/PROGRES.md) describes the current Station 07 milestone. Use `tools/check.sh` for the complete verification run.

Read the [shared 3D skill](.agents/skills/clove-3d/SKILL.md) for camera math,
aspect ratio, physics, FH and replay tests. Its two reference files travel with
the skill. Station 07 is paused at Wave 1. Audio is enabled by default.
Always use [Sculta](art/sculta/README.md) to create or revise 3D models,
including prototypes. Keep Blender sources for historical reference only.

## Project overview

CLove is a 2D game framework in C with OpenGL, in the spirit of LÖVE (Love2D).
Games are written as scripts — in **FH** (the default, a fast scripting language
vendored at `src/3rdparty/FH`) or in **Lua** — and the C engine provides
graphics, audio, input, filesystem, fonts, a UI toolkit and more. Tested on
macOS, Linux, Windows and Web (emscripten).

A game is a directory with a `main.fh` (and optional `config.fh`). The engine
calls lifecycle callbacks the script defines: `love_load`, `love_update(dt)`,
`love_draw`, plus optional input/window callbacks. See SKILLS.md for the full
scripting surface.

## Build

```sh
./build_osx.sh        # macOS  (cmake + make in build/)
./build_linux.sh      # Linux
./build_web.sh        # emscripten
# Windows: see README.md (MinGW + CMake), or cross-build from Linux:
cmake -S . -B build-win -DCMAKE_TOOLCHAIN_FILE=mingw-w64.toolchain.cmake
```

Or directly:

```sh
mkdir -p build && cd build && cmake ../ && make -j4
```

The binary is `build/clove`. Run a game by launching `clove` from the game's
directory (it loads `main.fh` from the current working directory), or pass a
packaged `.love` archive: `clove game.love`.

**On a developer's computer, run every game with `CLOVE_HIDDEN=1`** -- tests,
screenshots, bots, anything you start -- and with `SDL_AUDIO_DRIVER=dummy`
unless you need the sound. Nothing then appears on screen: no window, no Dock
icon, no menu bar, and the focus stays where the developer put it. The game
runs as usual otherwise, sound included. See "Hidden runs" below.

`USE_FH` (default ON) and `USE_LUA` select the scripting backend(s) — see the
`option(...)` lines near the top of `CMakeLists.txt`.

## Testing

```sh
./tests/run_tests.sh            # auto-detects build/clove; exit 0 iff all pass
```

Tests live in `tests/fh/` and run through the real engine. `test_*.fh` assert
via FH's `error()` and print `CLOVE_TEST_OK`; `xfail_*.fh` are expected to fail
(they lock in the binding argument-validation guards). See `tests/README.md`.
The runner, `tools/check.sh`, `tests/run_3d.sh` and the Python checks run every
game hidden unless `CLOVE_HIDDEN=0` is set.
The runner relies on the process exit code, which `main()` propagates from
`fh_main_activity_load` (0 = clean, 1 = script/engine error).

## Architecture

```
src/
  main.c               entry; dispatches to fh_ or lua_ main activity
  fh_mainactivity.c    FH game loop: init, config.fh, main.fh, love_* callbacks,
                       SDL event pump, shutdown (clove_finish)
  lua_mainactivity.c   the Lua equivalent
  fhapi/               FH <-> C bindings, one module per file (graphics*, audio,
                       image, filesystem, timer, math, keyboard, mouse,
                       joystick, physics, ui, event, love, config).
                       Lua mirror: luaapi/
  graphics/            OpenGL rendering: window/context, batch, font, canvas,
                       shader, mesh, quad, particlesystem, geometry, image, svg
  asset/               the worker-thread image loader behind love.asset
  audio/               OpenAL (via mojoAL/SDL) static + streaming sources
  image/               CPU-side image data (pixel get/set, load/save)
  math/                vectors, matrices, random, noise, triangulation
  physics/             the love.physics object model over Box2D 3
  nav/                 A* over grids and 3D graphs (love.nav), plain C99
  filesystem/, timer/, net/, tools/, ui/   supporting modules
  include/             CLove's own headers, plus vendored stb_image.c,
                       stb_image_write.h and stb_vorbis.c, all upstream and
                       unpatched (stb_image.c is upstream's stb_image.h; to
                       upgrade, copy the new file over it). stb_vorbis.h is
                       CLove's: it includes the .c's header part
  3rdparty/            vendored deps: FH, SDL3, box2d, mojoAL, microtar, slre,
                       microui, physfs, glew, noise, CMath
```

Engine functions are plain C (`graphics_*`, `audio_*`, ...). Each `fhapi/<m>.c`
wraps them as script-callable functions and registers them with
`fh_<m>_register(prog)` (called from `fh_mainactivity.c`).

## The vendored FH interpreter

`src/3rdparty/FH` is a full copy of the FH language
(https://github.com/MuresanVladMihail/FH), tracked here as plain files (no inner
`.git`), and it is **unpatched** — keep it that way. It used to carry three
local fixes; all three are upstream now (FH PRs #11 and #12), so an upgrade is
a plain copy:

```sh
for d in src tests docs tools; do
  rsync -a --exclude='*.o' --exclude='.DS_Store' --exclude='build/' \
        .../FH/$d/ src/3rdparty/FH/$d/
done
for f in .gitignore LICENSE Makefile README.md run_tests perf_report.sh perf_test.sh; do
  cp .../FH/$f src/3rdparty/FH/$f
done
```

Afterwards `diff -rq --exclude='*.o' .../FH/$d src/3rdparty/FH/$d` should come
back empty for each of the four directories. A file that upstream deleted stays
behind after `rsync -a`; that diff shows it, so delete it by hand. (`TODO` is
the one file here that upstream no longer has.) Copy `.gitignore` too. An old
copy had an unanchored `fh` line, and on macOS's case-insensitive file system
that silently ignored every new file under `tools/Sublime/FH`. Then
`python3 src/3rdparty/FH/tools/gen_editor_support.py --check` should pass. It
confirms that the editor support in `tools/` matches the interpreter it came
with.

What those fixes were, because they explain behaviour you may remember: the
`c_funcs` name map held pointers into an array that reallocs, and CLove
registers ~680 functions — well past the 512-entry growth chunk — so the ones
registered first stopped resolving and even `error()` came back as "unknown
variable or function"; `fh_call_vm_function()` computed the callee's register
window from `prev_frame->closure` and fell back to register 0 when a C
function called back into the script, scribbling over the outermost
function's registers; and the optional-include warning had no trailing
newline, so a missing `config.fh` ran into the next line of output.

**Networking lives in FH** (`src/3rdparty/FH/src/net`, on ENet in
`src/3rdparty/FH/src/enet`), not in `src/net/` -- that is the older blocking
TCP for the Lua backend, and its header defines the macros `UNIX` and
`WINDOWS`, so never include it next to FH's. CLove's part is small:
`CMakeLists.txt` globs the two FH directories and links `winmm` on Windows;
`fh_main_loop()` calls `fh_net_service()` right after `love_update`, which
sends what the script queued and keeps connections alive while a script does
not poll (`tests/fh/test_net.fh` fails without it); sessions are closed by
`fh_deinit()` in `clove_finish()`, before SDL goes down. There is no
`love.net.*`: scripts use FH's `net_*` / `net.*` directly. ENet's licence is
`licenses/enet`.

FH's public API is `src/3rdparty/FH/src/fh.h`. Notes for binding authors:
- Values carry separate integer and float types. `fh_get_number(v)` reads
  **either** (int or float) as a double; `fh_new_number(n)` makes a float.
  Prefer these in bindings so a script passing `10` vs `10.0` both work.
- `fh_optnumber` / `fh_optinteger` also convert across int/float.
- `fh_function_exists(prog, name)` — use before calling optional script
  callbacks so a missing function isn't a per-frame error.
- CMake globs `FH/src/*.c` + map/vec/regex/crypto/net/enet subdirs but **not**
  `FH/src/tar`; FH's `mtar_*` calls link against CLove's own
  `src/3rdparty/microtar` (the two microtar headers must stay identical —
  check that after every re-sync).
- A string, array or map a binding creates with `fh_new_string`/
  `fh_new_array`/`fh_new_map` stays reachable until that binding returns
  (`prog->c_roots`). To keep one longer, store it somewhere the collector
  sees (a global, a map the script holds) or pin it.
- `math`, `io`, `string`, `os` and `json` are FH globals: maps that expose
  FH's standard library as `math.sin` etc. (see SKILLS.md). Don't register a
  CLove global under one of those names.
- `pcall(f [, args...])` works on CLove's bindings, not only on script
  functions, so a failed `love.graphics.newImage()` is recoverable rather
  than fatal. See SKILLS.md; `tests/fh/test_pcall.fh` locks it in.
  `tests/check_api.py` checks that every registered function is reachable as
  `love.area.name` and that no flat `love_area_name` is.

## The Lua backend

**Deprecated.** It keeps building, and the CI job below checks that it does, but it gets no new
features or fixes. FH is CLove's scripting language.

`-DUSE_LUA=ON` builds the Lua backend (`src/lua_mainactivity.c`, `src/luaapi/`)
on Lua 5.5. `src/3rdparty/lua` is Lua's `src/` from the release tarball,
unmodified, plus its `doc/` and `README`. To upgrade, copy those over it again.
CLove's own `CMakeLists.txt` there leaves out `lua.c` and `luac.c`, which have
a `main()` each. The bindings read integer arguments with `l_tools_toInteger()`
and `l_tools_optInteger()` (`src/luaapi/tools.h`), which truncate as Lua 5.1
did; Lua's `lua_tointeger()` gives 0 for 127.5. Only the CI job
"lua backend (linux)" builds this backend, and it runs `tests/lua/run.sh` on
it. Run that after changing engine code the backend calls.

## Physics (Box2D)

`src/3rdparty/box2d` is Box2D **3.1.1**, vendored as plain sources
(`include/box2d/*.h` + `src/*.c`) from https://github.com/erincatto/box2d. To
upgrade, replace those two directories from a release tarball; there is nothing
patched in it. Box2D 3 is pure C, so the bindings call `b2*` directly.

It is built as its **own CMake target** rather than folded into the engine
glob, because it needs C17 (`_Static_assert`, anonymous unions) and the Linux
build puts `-std=c99` in `CMAKE_C_FLAGS`. `include_directories()` adds its
headers globally so the static `love` library can compile `src/physics/`
without linking it, the same arrangement freetype has.

`src/physics/physics.c` (+ `src/include/physics.h`) is only the object model
LÖVE's API needs on top of Box2D:

- **Pixels in, pixels out.** Scripts never see metres. `physics_scaleDown` /
  `physics_scaleUp` convert with `love.physics.setMeter()` (30 by default).
  Lengths and forces scale once, torque and rotational inertia twice.
- **A child retains its parent** (fixture -> body -> world; joint -> world and
  both bodies), and a parent keeps a *weak* list of live children only so
  `world:getBodies()` can enumerate them. This is LÖVE's lifetime model: an
  unreferenced body is collected and leaves the world.
- **Every Box2D object carries its CLove wrapper in `b2*_GetUserData`**, which
  is how a contact event or `b2Body_GetShapes()` gets back to a script object.
- **A destroyed object stays addressable.** Box2D 3's ids are generation
  checked, so `physics_*_isValid()` can tell, and the bindings turn a call on a
  destroyed object into a script error rather than a crash — that is what
  `tests/fh/xfail_physics_destroyed_body.fh` locks in.
- A chain shape becomes a `b2Chain`, not a `b2Shape`; `physics_Fixture` carries
  both id kinds and `fixture_shape_id()` in the binding rejects the operations a
  chain cannot do.

The API's differences from LÖVE 11 (no gear/pulley joints, callbacks by name,
number/string user data) are listed in SKILLS.md.

## The vendored SDL3

`src/3rdparty/SDL3` is an SDL 3 release tarball (`SDL3-x.y.z.tar.gz` from
https://github.com/libsdl-org/SDL/releases), **unpatched**. Leave out every
directory named `test` or `examples` (`test/`, `src/test/`, `cmake/test/`,
`src/hidapi/windows/test/`, `VisualC/examples/`), along with SDL's own `CLAUDE.md`
and `AGENTS.md`, which would otherwise be read as instructions for this
repository:

```sh
rsync -a --delete --exclude=/CLAUDE.md --exclude=/AGENTS.md --exclude=test/ \
      --exclude=examples/ --exclude='*.hlsl' .../SDL3-x.y.z/ src/3rdparty/SDL3/
```

SDL's own `src/render/gpu/shaders/.gitignore` ignores the `*.hlsl` files.
About three dozen files ship with CRLF line endings, most of them Visual
Studio projects and `.bat` files. They are committed with LF, which is what
`core.autocrlf=input` does; with CRLF they would show up as changed. After the copy,
`diff -rq --strip-trailing-cr -x test -x examples -x CLAUDE.md -x AGENTS.md
-x '*.hlsl' .../SDL3-x.y.z src/3rdparty/SDL3` should list only
`VisualC/VisualC`, which holds nothing but an `examples` directory.
`REVISION.txt` names the tag's commit. CLove calls two SDL internals,
`SDL_AudioDeviceFormatChanged()` and `SDL_FindPhysicalAudioDeviceByHandle()`,
from `tests/input/events.c`. Those only link from the static build, so check
`src/audio/SDL_sysaudio.h` after an upgrade. Also check the SDL functions CMake
renames in `mojoal.c` (see below).

## Audio: mojoAL and what CLove adds

`src/3rdparty/mojoAL/mojoal.c` is upstream (https://github.com/icculus/mojoAL),
**unpatched** — keep it that way. What it lacks is done around it:

- **The limiter** (`src/audio/output.c`) sits between mojoAL and the device.
  CMake compiles mojoal.c with `SDL_OpenAudioDeviceStream` defined as
  `audio_openDeviceStream`, which gives mojoAL a stream of CLove's to mix into.
  Do not move it to `SDL_SetAudioPostmixCallback()`: with one set, SDL clips
  the mix to full scale *before* calling it, so it looks limited and is not.
- **A stream's position** comes from `chunks[]`, what each queued buffer holds.
  mojoAL's `AL_SAMPLE_OFFSET` divides by a float32 frame, so it is half of the
  truth for 16-bit data; `audio_StreamSource_tell()` reads `AL_BYTE_OFFSET`.
- **Every queue starts with an empty buffer** (`primeQueue()`): a source stopped
  and played before the mixer has run loses its first one.
- **The pan law is mojoAL's**, -3 dB for a centred mono source; SKILLS.md says
  why it stays.
- **stb_vorbis** (`src/include/stb_vorbis.c`) is upstream v1.25, unpatched. To
  upgrade, copy the new file over it; `stb_vorbis.h` needs no change. Then run
  `test_audio_stream_seek` and `test_audio_stream_tell_loop`: the first checks
  that seeks land on the sample, the second that loops stay gapless. Since 1.23
  `stb_vorbis_decode_filename()` fails with any negative number, not just -1.

To hear a change without hearing it: `SDL_AUDIO_DRIVER=disk
SDL_AUDIO_DISK_OUTPUT_FILE=mix.raw` records the mix as float32 stereo, 44.1 kHz.

## Asynchronous loading

`src/asset/asyncload.c` is an SDL_Thread pool that decodes images off the main
thread; `src/fhapi/asset.c` is `love.asset` on top of it. Two invariants:

- **The GL upload stays on the main thread.** A worker produces an
  `image_ImageData` — pixels in memory — and `love.asset.take()` turns that
  into a `graphics_Image`. A GL context belongs to one thread.
- **A `Job *` is only valid while the lock is held.** The job array is one
  contiguous block that `asyncload_requestImage()` reallocs as it grows, so a
  worker that unlocks and decodes must re-find its job by id afterwards
  (`findJob`), never keep the pointer. That is what the comment in
  `worker_main()` is about.

Vector art is refused on purpose: `src/graphics/svg.c` keeps one shared
`NSVGrasterizer`. `image_ImageData` grew an `ownsPath` flag for this — the
worker's copy of the path outlives the worker, so the ImageData frees it,
while the four ordinary constructors keep borrowing the caller's string.

## Path finding (A*)

`src/nav/nav.c` (+ `src/include/nav.h`) is CLove's own A*, plain C99 with no
engine or FH dependency, so `tests/nav/run.sh` tests it alone under ASan and
UBSan against a Dijkstra oracle (the CI job `nav`). `src/fhapi/nav.c` is
`love.nav` on top; `docs/astar/README.md` documents both. Invariants:

- **A query holds its map twice**: a C reference (`nav_Map_retain`), so the
  collector may free a query and its map in either order, and the query's
  c_obj `retained` slot holds `[map, cached path]`, so `getMap()` returns the
  script's own object. Nothing is allocated after the query's c_obj is made in
  `request()` -- a fresh c_obj is not a C root.
- **Determinism is part of the contract**: the heap orders by (f, h, node id),
  and `step(n)` is only "stop after n pops", so slicing never changes a
  result. Tests compare sliced and one-shot searches path for path.
- **Storage is never cleared**: workspaces are pooled per map and a stamp per
  search says which entries are current. A change to the map moves its
  revision; a pending query on an older revision is invalidated, not finished.
- Every pending query joins one `nav_Scheduler` in the binding;
  `love.nav.update(budget)` runs it. A collected query unlinks itself.

The editor's Navigation tool is `opt/packages/editor/nav.fh` plus `nav/`, and
the scene package reads its data back (`scene.nav_*`). Two former FH limits
shaped that code:

- Every global initializer of a program compiles into one function, and a
  function used to hold at most 255 constants (names included), which the
  editor's globals nearly filled. FH PR #33 lifted that: a function's pool
  now holds 262,144 constants, and constants past the first 255 are loaded
  into a register first. Settings kept in functions or on the app map
  because of it are still fine.
- FH's compiler used to merge inner functions with identical code and
  constants without comparing their upvalues, so `t.a = fn() { return a; };
  t.b = fn() { return b; };` made `t.b()` return `a`. Fixed upstream (FH
  PR #29), and closures made in loops now keep their own round's variables
  too, but existing code may still keep such state in one private map
  (`my.a`, `my.b`); that remains correct.

## The error screen and screenshots

A script error used to print a traceback and close the window. `src/error/`
draws it instead, in the logo's colours (`#E33C77` body, `#FB78AC` frame), with
the message, its location, the call stack and a key to copy the lot. It runs
its own loop after the game's is over; the process still exits non-zero, so
tests and CI are unaffected.

- It is entered from `clove_fail()` in `fh_mainactivity.c`, which every fatal
  script path goes through. `fh_get_error()` renders into the buffer it
  returns, so it is called once and the result copied.
- **`tests/run_tests.sh` sets `CLOVE_NO_ERROR_SCREEN=1`.** Without it every
  `xfail_*` test would sit on a screen waiting for a keypress. `config.fh` can
  also switch it off with `error_screen = false`.
- Whatever the game left bound — a canvas, a shader, a scissor, a transform —
  is cleared first (`graphics_setCanvas(NULL)` then `graphics_reset()`), or
  none of it would draw.

Two environment variables take the pictures in README.md:
`CLOVE_SCREENSHOT=<path>` with an optional `CLOVE_SCREENSHOT_FRAME=<n>`
(see `screenshot_tick()` in `fh_mainactivity.c`) grabs one frame of a running
game and quits; `CLOVE_ERROR_SCREENSHOT=<path>` does the same for the error
screen. `tools/make_screenshots.sh` drives every example through them into
`opt/data/`. Re-run it after anything that changes how the examples look.
Both work in a hidden run, and that is how to take them on a developer's
computer.

## Hidden runs (CLOVE_HIDDEN=1)

Agents run games all day on the developer's Mac, and every visible run opens
a window, takes the focus and adds a Dock icon. `CLOVE_HIDDEN=1` (unset, empty
or `0`: visible) runs the game with nothing on screen and everything else
working: the loop, audio, injected input (`CLOVE_TEST_INPUT`), and
`CLOVE_SCREENSHOT` / `CLOVE_ERROR_SCREENSHOT`, which photograph the frame the
window would have shown. **Use it for every run on a developer's computer**,
with the bare `build/clove` (see the Dock below), and add
`SDL_AUDIO_DRIVER=dummy` unless the sound matters: hidden mode hides the
screen, not the speakers.

```sh
CLOVE_HIDDEN=1 SDL_AUDIO_DRIVER=dummy CLOVE_SCREENSHOT=/tmp/frame.png CLOVE_SCREENSHOT_FRAME=120 ./clove
```

How it works:

- `main()` reads it first, before anything starts SDL, and calls
  `graphics_setHidden()`. That sets `SDL_HINT_MAC_BACKGROUND_APP`, so on macOS
  the process is a background app: no Dock icon, no menu bar, never activated;
  and `SDL_HINT_VIDEO_ALLOW_SCREENSAVER`, so the display may sleep, which SDL
  otherwise prevents while a game runs. `graphics_init()` creates the window
  with `SDL_WINDOW_HIDDEN` (and sets the flags before it can return without a
  window, so a window `setMode()` creates later is hidden too), as it does
  every desktop window, and nothing shows it: CLove calls `SDL_ShowWindow()`
  only for the window of a visible run, with its first frame (see "The window
  appears with the first frame" below), and never `SDL_RaiseWindow()`.
- **The Dock icon needs the bare binary.** A process started from inside a
  `.app` bundle (`tools/make_app_bundle.sh`, `tools/package_aurelia.sh`) is
  made a regular app by its `Info.plist` before SDL starts, and the hint
  cannot undo that: it gets a Dock icon although its window stays hidden. A
  hidden run started there says so in its log (`... started from inside a .app
  bundle ...`). Run `build/clove` itself.
- **A hidden run is always windowed.** SDL keeps a fullscreen request for a
  hidden window pending until the window is shown, which it never is. So a
  game configured fullscreen draws, photographs and reports
  (`love.window.getDimensions()`) its windowed size, not the display's. Other
  size queries answer what the game asked for.
- **The window's own framebuffer, where it keeps what is drawn.** OpenGL
  leaves the pixels of a window that is not on screen undefined, so at
  start-up `graphics_initHiddenScreen()` clears the hidden window's framebuffer
  to two colours and reads each back. macOS and Mesa (X11, EGL) keep them, and
  there the frames are drawn and read exactly where a visible run draws them:
  a hidden picture is the visible one byte for byte. Where the probe fails,
  on Windows (WGL reports a hidden window's samples but never resolves them,
  so its edges come back unsmoothed), or with `CLOVE_HIDDEN=offscreen`, frames
  go to an offscreen framebuffer, the GL backend's (section 4 of
  `src/graphics/backend/gl/gl_backend.c`): RGBA8, depth 24 and stencil 8, as many samples
  as the window's pixel format, following the size through
  `graphics_updateViewport()`. Its pictures can differ from the window's on
  edges: a driver may draw a window upside down underneath (macOS and Mesa
  do), so a pixel exactly on a triangle's edge can fall to the other triangle
  and the samples along a smoothed edge lie mirrored -- up to a quarter of
  full intensity per pixel with 4 samples (54/255 measured on macOS, 144
  pixels of the test scene's circle). Every pixel a shape covers whole is
  identical. A hidden run logs `Hidden window (CLOVE_HIDDEN): frames drawn in
  the window's own framebuffer, N samples` (or `... drawn offscreen, ...`); no
  such line, no hidden run.
- **The screen is bound in one place.** `graphics_screenFramebuffer()` knows
  which framebuffer is the screen; `graphics_bindScreen()` binds it at
  start-up, in `graphics_setCanvas(NULL)` (the error screen goes through it
  too) and at the end of `graphics_Canvas_new()`, and
  `graphics_captureScreenshot()` reads it, also while a canvas is bound.
  Anything new that means "draw on the screen again" must call
  `graphics_bindScreen()`, never `glBindFramebuffer(..., 0)`, or an offscreen
  run draws into a framebuffer nobody reads.
- **SDL never waits for vsync.** `graphics_swap()` swaps as on screen -- the
  swap is where macOS and Mesa make the window's framebuffer follow a new
  size -- but SDL's swap interval stays 0, because with vsync on macOS waits
  for a display link that need not fire for a window not on screen. With
  vsync on, `graphics_presentHidden()` waits one refresh of the display
  itself, so a hidden game keeps the speed it has on screen; with vsync off
  (as under `CLOVE_SCREENSHOT`) it runs flat out.
- A script error in a hidden run skips the error screen, which nobody could
  read or close, unless `CLOVE_ERROR_SCREENSHOT` asks for its picture.
  `love.mouse.setPosition()` (and `setX()` / `setY()`) push the motion event a
  warp would have sent, so the game and the built-in UI see the move with the
  next events, as on screen, while the pointer on the desktop stays put: SDL
  would warp the real pointer even for a hidden window.
  `love.window.hasFocus()` is true, as for the window in front, and
  `love_focus` is never called. `love.window.isVisible()` answers what a
  window on screen would: false until the first frame is presented, true
  after.

`tests/hidden/run.sh` (run by `tools/check.sh`) checks the pixels and sizes of
a hidden frame, of a canvas made half-way through a frame and of a frame after
`setMode()` to a bigger size, each on the screen the engine picks and
offscreen, and of the error screen; on macOS and Linux CI the engine must pick
the window's own framebuffer. It watches a hidden run that calls everything
that could show its window from outside: on macOS
`tests/hidden/no_window.swift` fails if one of its windows is ever on screen,
if it gets a Dock icon, becomes the active app or keeps the display awake; on
Linux `tests/hidden/no_window_x11.py` fails if one is ever mapped. In CI, and
locally with `CLOVE_CHECK_VISIBLE=1`, it also compares a hidden frame with a
visible one (byte for byte when drawn in the window's own framebuffer on macOS
or Linux), and `tests/run_3d.sh` does the same for a 3D frame. CI keeps the
visible path covered: the Linux clang and macOS Intel jobs run the suite with
`CLOVE_HIDDEN=0`. A game's own scripts (`tools/shot.sh` and the like) pass it
through like any other variable, so they need an engine built with hidden
mode and should set `CLOVE_HIDDEN=1` themselves.

## The window appears with the first frame

A desktop window (macOS, Linux, Windows) is created with `SDL_WINDOW_HIDDEN`
in every run, so nothing stands empty on screen while `config.fh` and
`love_load` load and size it; shown at creation, it was black on Windows, at
the size it had before the game set its own. `graphics_swap()` shows it once
(`graphics_showWithFirstFrame()`): with the first frame drawn, after
`glFinish()`, and before the present, because on Windows SDL paints a window
black the first time it shows it. The `glFinish()` matters where a driver
draws only when it is flushed: llvmpipe does, and a window shown before then
stood black while it drew (`tests/first_frame` catches it).
`SDL_ShowWindow()` is what `SDL_CreateWindow()` calls for a window created
visible, so the focus goes as it always did, and CLove does not raise it.
Things to know:

- **The first frame is drawn at the window's final size.**
  `graphics_beginFrame()`, which the game loop and the error screen call
  before they draw a frame, readies the window once before the first one:
  `SDL_SyncWindow()` (X11 resizes when the server answers), the viewport at
  the size SDL then reports, and one swap with the swap interval at 0 and
  nothing drawn (a cleared frame if the window is already shown), because
  the swap is where Mesa and macOS make the window's framebuffer follow a
  new size. Without it a window that `love_load` had
  made bigger got its first frame in the old size's corner (seen under Xvfb
  and Wine).
- **Full screen asked for before the first frame.** SDL keeps a full-screen
  request for a hidden window pending (`SDL_GetWindowFlags()` reports it) and
  applies it as it shows the window. Meanwhile `graphics_getWidth()` /
  `getHeight()` answer the size the window will have then
  (`graphics_fullscreenTarget()`: the requested mode's size, or the display's
  bounds for "desktop"), as master did with the window shown, and full screen,
  at once; `graphics_getDPIScale()` reads the window's own size. On Windows
  SDL makes the window full screen inside `SDL_ShowWindow()`
  (`FULLSCREEN_ON_SHOW`), so `graphics_stageFullscreen()` gives the hidden
  window the full-screen place and size first -- without a border, which
  Windows would keep within the screen, and without a maximum size, which
  `love.window.setMode()` sets to its size -- the first frame is drawn there,
  and `graphics_unstageFullscreen()` puts back the windowed size, place,
  border and maximum size before the show, for SDL to restore when the game
  leaves full screen. Under Wine the window maps full screen and shows frame
  1 within 7-20 ms, as a windowed one does. Anything that changes the window's
  mode during that frame unstages it first. On macOS (an animated change of
  Space) and X11/Wayland (the window manager acts after the map) full screen
  comes after the show, so there the window is shown in
  `graphics_beginFrame()`, before the first frame is drawn, and
  `SDL_SyncWindow()` waits for the change; the window is black while frame 1
  is drawn, and `isVisible()` is true in the first `love_draw`. A hidden run
  answers the same from `graphics_beginFrame()` (`graphics_answerAsShown()`),
  but never applies the request and keeps its windowed size.
- **Anything that draws a frame for the screen** calls `graphics_beginFrame()`
  before it and `graphics_swap()` after: the game loop, the deprecated Lua
  loop and the error screen, so an error in `love_load` comes up in a window
  on screen.
- A box from `clove_fail_graphics()` (no OpenGL 3.3) has no window behind it
  when the window was never shown.
- iOS (UIKit shows its window itself) and the web keep their windows as they
  were; a hidden run never shows its window.

`tests/fh/test_window_visible.fh` checks `love.window.isVisible()` through
`config.fh`, `love_load`, the first `love_draw` and after; `tools/check.sh`
runs it once more with `CLOVE_HIDDEN=0` on every OS in CI (and with
`CLOVE_CHECK_VISIBLE=1`), where it reads SDL's flags.
`tests/first_frame/watch_x11.py` (run by `tools/check.sh` on Linux in CI, or
with `CLOVE_CHECK_VISIBLE=1`, under Xvfb only) watches the window from
outside: unmapped while `love_load` runs, mapped at `love_load`'s size showing
frame 1 first, and the error screen in a window on screen for an error in
`love_load`. Frame 1 is slow to draw there, in `love_draw` and on the GPU, so
a window shown before it was drawn, or before `glFinish()`, is caught.
`tests/first_frame/fullscreen` (`CLOVE_HIDDEN=0`, Linux and Windows in CI)
asks for full screen in `config.fh` and in `love_load`: `love_load` sees the
desktop size; on Windows the first frame is drawn at it with the window off
screen, and leaving full screen gives back `config.fh`'s size.

## Writing bindings (conventions)

A binding has the signature
`int fn(struct fh_program *prog, struct fh_value *ret, struct fh_value *args, int n_args)`.

- **Validate `n_args` before indexing `args[]`.** Reading `args[k]` without
  checking the count is an out-of-bounds read (several such bugs have been
  fixed — the `xfail_*` tests guard against their return).
- Check types with `fh_is_number`, `fh_is_string`, `fh_is_c_obj_of_type(...)`.
- Return failures with `fh_set_error(prog, "...")` (returns -1), never by
  crashing.
- Wrap engine objects with `fh_new_c_obj(prog, ptr, free_cb, TYPE_ID)`; provide
  a free callback and return `null` (not a c_obj over `NULL`) when the object
  is absent.
- Register new functions in the module's `c_funcs[]` table and, if it's a new
  module, call its `fh_*_register` from `fh_mainactivity.c`.

## Vector art

`.svg` files load through the ordinary image path: `image_ImageData` keeps the
parsed drawing (`src/graphics/svg.c`, nanosvg + nanosvgrast from
`src/include/`), `graphics_Image` takes it over in
`graphics_Image_new_with_ImageData()` and re-rasterizes it in
`graphics_Image_draw()` when the image is drawn bigger than its current
texture. Two invariants to keep in mind when touching that code:

- `graphics_Image.width/height` is the size the drawing was **authored** at and
  must not follow the texture; `texWidth/texHeight` is the texture.
- The `svg_Document` has exactly one owner. `image_ImageData_releaseVector()`
  hands it from the image data to the image, which frees it in
  `graphics_Image_free()`.

Scripting side and the Inkscape caveats: see SKILLS.md.

### The vendored nanosvg is patched — do not overwrite it blindly

`src/include/nanosvg.h` and `nanosvgrast.h` are upstream
(https://github.com/memononen/nanosvg) **plus a clip path implementation that
upstream does not have and has never had** (issue #141 is still open). Pulling
fresh copies from upstream silently removes it, and every `.svg` that came
through cairo — anything converted from PDF/EPS/AI — goes back to rendering its
gradient shapes as coloured rectangles, because cairo states those shapes as a
rectangle plus a `<clipPath>`. `tests/fh/test_svg_clip.fh` fails if the patch
is lost. To upgrade nanosvg, re-apply the patch on top:

- `nanosvg.h`: `NSVGclipPath` (public), `clipPaths`/`clipPathCount` on
  `NSVGshape`, `clipPaths` on `NSVGimage`, `NSVGclipRef` and the clip fields on
  `NSVGparser`, `clipPathIds`/`clipPathCount` on `NSVGattrib`,
  `nsvg__parseClipPath`, `nsvg__parseShapeElement` (the shape dispatch factored
  out so `<clipPath>` children reuse it), `nsvg__addClipRef`,
  `nsvg__clipPathForBounds`, `nsvg__resolveClipPaths`,
  `nsvg__scaleShapeGeometry`, the `clip-path`/`clip-rule` cases in
  `nsvg__parseAttr`, and clip-aware teardown (`nsvg__deleteShapes`).
- `nanosvgrast.h`: the `clip`/`clipMask`/`stencil`/`maskTarget`/`yMin`/`yMax`
  fields on `NSVGrasterizer`, `nsvg__rasterizeFill`, `nsvg__buildClipMask`, and
  the mask-blit plus clip-modulation branches in `nsvg__rasterizeSortedEdges`.

The masks are 8-bit coverage buffers built per shape and only over that shape's
device-space bounds, so the cost is proportional to what is actually clipped:
on a 2.9 MB, 1029-path cairo drawing it is ~5% of the rasterization time.

## iOS

Work in progress; the plan, decisions and status are in `docs/IOS_PORT.md`.
What every change has to respect:

- `CLOVE_IOS` (from `TargetConditionals.h`, in `src/include/utils.h`) is an
  iPhone/iPad build and does **not** define `CLOVE_MACOSX`/`CLOVE_DESKTOP`.
  `CLOVE_ES` is the OpenGL ES 3.0 path, `CLOVE_MOBILE` touch + OS-owned
  lifetime. Guard iOS-only code with these, never with `__APPLE__`.
- On iOS the window's framebuffer is SDL's own FBO, not 0: go back to the
  screen with `graphics_bindScreen()` (`graphics_screenFramebuffer()` knows
  which framebuffer that is), never by binding 0. `CLOVE_HIDDEN` is ignored
  on iOS.
- On iOS sizes and pointer positions are pixels (high-density window).
- The game lives in `<App>.app/game/` (read-only on a device; the simulator
  does not enforce it). `platform_init()` chdirs there.
- Build/run: `platform/ios/build_ios.sh` (CMake, Xcode generator;
  `--sdk iphoneos` for an unsigned device build). The iOS half of the target
  is `platform/ios/ios.cmake`: names (`CLOVE_IOS_APP_NAME` has no spaces,
  `CLOVE_IOS_DISPLAY_NAME` may), icon (`CLOVE_IOS_ICON`, nearest-neighbour
  for pixel art), launch colour (a generated storyboard), signing
  (`CLOVE_IOS_TEAM_ID`, off when empty). A game's `.cloveignore` keeps files
  out of the app (`platform/ios/bundle_game.sh`).
- Tests on the simulator: `platform/ios/run_tests_sim.sh --device <UDID>`.
  `main()` calls `exit()` on iOS when the game ends (SDL's UIKit glue
  would keep an empty app alive), but simctl hides the exit code, so the
  runner judges by the console (`CLOVE_TEST_OK`, `ERROR:`). CI:
  `.github/workflows/ios.yml`.
- The app lifecycle (`src/platform/lifecycle.c`): SDL3 gives background /
  foreground / terminate / low-memory only to event watchers, twice each on
  iOS. In the background nothing may touch GL (a device kills the app), so
  the main loop polls the events ten times a second (not
  `SDL_WaitEventTimeout`, which polls every millisecond on UIKit) and audio
  is suspended with `alcSuspendContext` (mojoAL and `src/audio/device.c`
  stay as they are). With no audio device at all (`audio_isAvailable()`
  false) every source is silent: it loads and never plays.
- Touch: `src/touch.c` turns SDL's fingers into `love_touchpressed/moved/
  released` with small stable ids, in pixels; `love.touch.*` polls.
- SDL3's configure checks are preseeded on iOS (`platform/ios/sdl_preseed.cmake`,
  ~4 minutes -> seconds). After an Xcode/SDK upgrade, or when SDL is
  re-vendored, run `platform/ios/update_sdl_preseed.sh` and review the diff.
- FH compiles for iOS as vendored (FH PR #28: no `system()` there); there is
  no shim any more.

## Graphics backends (in progress)

The OpenGL code is moving behind a C backend interface so that a Metal
backend can sit next to it. `docs/GRAPHICS_BACKEND.md` is the binding spec;
read it before changing graphics code, the graphics headers in `src/include/`,
`src/scene3d/render.c` or the shader bindings. Done so far (phase 0a): the
spec, a draft `src/graphics/backend/backend.h` that the engine does not build
yet (`tests/gfx_backend/check.sh` keeps it valid C99, C++11 and Objective-C),
and golden images. The shader translator it uses on Metal,
`src/graphics/shaderxc/`, is already on master.
`tests/golden/run_golden.sh [--3d]` draws every scene in `tests/golden/scenes`
and compares it bit for bit with `tests/golden/expected`; the refactor must
keep them identical. It runs clove only on Linux, and through Docker on a
Mac, so it opens no window there.

## Platform gotchas

- **Wayland and EGL on Linux**: under Wayland (and X11 with
  `SDL_VIDEO_FORCE_EGL=1`) SDL makes an EGL context, and there is no GLX
  display. `glewInit()` then returns `GLEW_ERROR_NO_GLX_DISPLAY` even though
  the GL functions loaded, so `graphics_loadGL()` calls `glewContextInit()`
  only. Never go back to `glewInit()`, and test GL changes on EGL too:
  `tools/check.sh` does on Linux. A packaged game tested only under
  `xvfb-run` ran on GLX and missed this.
- **The audio device changing format** (the player unplugs a monitor or
  headphones, and the system moves the output elsewhere): mojoAL switches its
  context to the new device's channel count but keeps the old frame size, so
  with more channels than before every mix wrote past the end of its buffer.
  The heap was corrupt from then on, and `alcCloseDevice()` aborted at exit
  ("pointer being freed was not allocated"). CLove keeps mojoAL's context in
  the format it was made with and lets SDL convert: CMake routes mojoal.c's
  `SDL_GetAudioStreamDevice` and `SDL_GetAudioDeviceFormat` to
  `src/audio/device.c`; mojoal.c is still upstream's. `tools/check.sh` runs
  `tests/audio_device`, where a test-only hook (`CLOVE_TEST_INPUT=audio-format`
  in `tests/input/events.c`) changes the dummy device from stereo float to 8
  channels of 8-bit samples, so the old bug would play the sound 4x too fast.
- **macOS shutdown (fixed):** the bundled SDL 2.0.8 CoreAudio backend used to
  block ~15s closing the audio device at exit (`mojoAL alcCloseDevice` → SDL,
  and via `SDL_Quit`). This was fixed by upgrading the vendored SDL to
  2.32.10 (see `CHANGELOG.md`); `clove_finish()` in `fh_mainactivity.c` now
  runs the same full teardown (`audio_close()` before `graphics_shutdown()`'s
  `SDL_Quit()`) on every platform, with no `__APPLE__`-specific early exit.
- Build artifacts (`/build/`, `/cmake-build-*/`) and the local `glew-old/`
  backup are gitignored; don't commit them. Those rules are anchored to the
  repository root on purpose — unanchored patterns used to swallow vendored
  files (`src/3rdparty/glew/build/cmake/`, `src/3rdparty/SDL2/src/core/**`), so
  a fresh clone wouldn't configure. When adding to `.gitignore`, anchor the
  pattern and check `git status --ignored` afterwards.
- **Windows (MinGW-w64):** the CI job `windows-mingw` cross-builds
  `clove.exe` with Ubuntu's MinGW (`mingw-w64.toolchain.cmake`) and fails if
  the exe imports a DLL of its own (`lib*`, SDL, glew, FreeType, OpenAL). What
  that build needs and is easy to undo: the MSVC flags stay inside
  `if(MSVC)`; `AL_LIBTYPE_STATIC` (mojoAL is compiled in, not an OpenAL DLL);
  `BUILD_SHARED_LIBS` is set OFF as a normal variable before freetype, because
  glew's `option(BUILD_SHARED_LIBS ... ON)` otherwise turns freetype into a
  shared library from the second configure on, on every platform; and no
  `<tgmath.h>` before SDL's headers (its `ceil` macro breaks MinGW's
  `intrin.h`).
- Every vendored dependency under `src/3rdparty/` is tracked as plain files —
  no submodules, no `.gitmodules` (microui used to be a stray gitlink and came
  out empty on a clone).
```
