# CLove on iOS

The plan, the decisions behind it and the state of the port of CLove (and of
the FH game *Stuck in the Box*) to iPhone and iPad. First target: the iOS
Simulator. Later, not now: real devices, TestFlight, the App Store.

Desktop (macOS, Windows, Linux) must keep working exactly as before. Every
iOS difference in the engine is behind `CLOVE_IOS` / `CLOVE_ES` /
`CLOVE_MOBILE` or `if(IOS)` in CMake, and the desktop test suite runs on
every commit (pre-commit hook).

Base branch for all iOS work: **`claude/ios-port`**.

---

## 1. What the spike proved

On the iPhone 17 Pro simulator (iOS 26.2 runtime, Xcode 27.3, SDK
iphonesimulator27.3), from branch `claude/ios-port`:

- CLove builds for `arm64-apple-ios16.0-simulator` with the project's own
  CMakeLists.txt (Xcode generator), as `CLove.app` with a game inside.
- SDL3 3.4.16 (vendored) runs it through UIKit: `SDL_main.h` turns CLove's
  `main()` into `SDL_main()`, and the existing blocking game loop runs
  inside the app's launch callback. Nothing in the loop had to change.
- OpenGL ES 3.0 through EAGL: `OpenGL ES 3.0 APPLE-23.0.2`, `GLSL ES 3.00`.
  The desktop GL 3.3 core renderer works on it with a different GLSL
  preamble, no GLEW, and the default framebuffer read from the context.
- Full screen, landscape, native resolution: the window is 2622 x 1206
  pixels (874 x 402 points at 3x), no letterboxing by iOS.
- A tiny FH script (platform/ios/demo/main.fh) draws shapes and text, and a
  tap reaches `love_mousepressed` at the exact pixel it was drawn at
  (tap at 1100,500 points of the 1568x721 screenshot = 1839,836 pixels).
- **Stuck in the Box runs unmodified**: title, arena, autoplay bot, art,
  29/29 sounds, the 960x640 picture scaled to 1809x1206 with black bars at
  the sides.
- An engine test (`tests/fh/test_window_safearea.fh`) passes inside the app
  and the app exits when the script calls `love_event_quit()`.
- Background (open Settings) and back: same process, drawing resumes.

Proof screenshots (scratchpad, not in git):
`/private/tmp/claude-501/s/365729466569/scratchpad/ios/spike_ios_simulator.png`
(demo with a tap), `.../stuck_arena.png` (the game).

Measured numbers worth remembering:

| What | Value |
|---|---|
| Safe area, iPhone 17 Pro landscape | x 186, y 0, w 2250, h 1146 of 2622 x 1206 px (62 pt each side, 20 pt home indicator) |
| Pixel density | 3 (`love_graphics_getDPIScale()`) |
| Game picture | 960x640 scaled 1.884 -> 1809 x 1206, bars 406 px each side |
| Demo fps (simulator) | ~240: **nothing paces the loop on iOS** (see risks) |
| Game fps (simulator, 3x) | ~12: the simulator's GLES is "Apple Software Renderer", fill-bound |
| Game fps (simulator, `CLOVE_IOS_LOW_DPI=1`) | ~90 |

---

## 2. Decisions

### 2.1 Build: CMake, `CMAKE_SYSTEM_NAME=iOS`, Xcode generator

The same CMakeLists.txt, with an `if(IOS)` branch. Not a hand-made Xcode
project: the sources are globbed and a second list drifts (that is what
happened to build_web.sh). The Xcode generator because device builds,
signing, archives and TestFlight uploads all want an .xcodeproj, and CMake
makes one.

- The `clove` target becomes `MACOSX_BUNDLE`; `OUTPUT_NAME` is
  `CLOVE_IOS_APP_NAME` (default `CLove`).
- `platform/ios/Info.plist.in`: landscape only, `UIRequiresFullScreen`,
  status bar hidden, `UILaunchScreen` (an empty dict -- without a launch
  screen iOS runs the app letterboxed), device family iPhone + iPad.
- The game: `CLOVE_IOS_GAME_DIR` (default `platform/ios/demo`) is rsynced
  into `<App>.app/game/` after every build. A `.cloveignore` in the game
  (rsync exclude patterns, e.g. `/dist/`) keeps junk out.
- No GLEW on iOS. `-DSTATIC_LIB=OFF` (the `love` library is a desktop thing).
- Cache variables: `CLOVE_IOS_GAME_DIR`, `CLOVE_IOS_APP_NAME`,
  `CLOVE_IOS_BUNDLE_ID` (default `org.clove.app`), `CLOVE_IOS_VERSION`,
  `CLOVE_IOS_BUILD`.
- `platform/ios/build_ios.sh` drives it all: configure, build, install,
  launch (see section 4).

### 2.2 Platform macros

`src/include/utils.h` now asks `TargetConditionals.h`: an iPhone/iPad build
defines **`CLOVE_IOS`** (and `CLOVE_ES`, `CLOVE_UNIX`, `CLOVE_MOBILE`) and
does **not** define `CLOVE_MACOSX` or `CLOVE_DESKTOP`. Before this, any
`__APPLE__` build was "macOS desktop" and pulled in GLEW.

- `CLOVE_ES`: OpenGL ES 3.0 / GLSL ES 3.00 rendering path (iOS today).
- `CLOVE_MOBILE`: touch screen, OS-owned app lifetime, read-only game dir.
- Android's old `CLOVE_ANDROID` GLES2 path is dead code (its build script
  says "NOT WORKING"); `CLOVE_ES` is the switch a future Android port should
  reuse, with ES 3.0.

### 2.3 Renderer: OpenGL ES 3.0 through SDL3's UIKit backend

The desktop renderer is GL 3.3 core: VAOs, `GL_R8`/`GL_RG8` + swizzles,
32-bit indices, `in`/`out` GLSL. All of that is ES 3.0. So iOS shares the
renderer, and the differences are small and in a few places:

- `list_shaders.h`: `#version 300 es` + default precision instead of
  `#version 330 core`.
- `gl.h`: `<OpenGLES/ES3/gl.h>`, `GLES_SILENCE_DEPRECATION`.
- `graphics.c`: ES 3.0 context attributes; full-screen, borderless,
  high-pixel-density window; no MSAA (see risks); **the window's framebuffer
  is not 0 on iOS** -- SDL renders into its own FBO -- so
  `graphics_getDefaultFramebuffer()` exists and canvas.c binds it instead
  of 0.
- `gltools.c`: anisotropy is detected with `glGetStringi` instead of GLEW;
  no `GL_TEXTURE_LOD_BIAS`; `glGetTexLevelParameteriv` (ES 3.1) is not
  called -- level 0 is assumed uploaded, which every caller does first.

Why not Metal now: OpenGL ES still ships in the iOS 27.3 SDK, runs on the
GPU on devices, and keeps one renderer for every platform. Rewriting the
renderer for Metal (or SDL_GPU) is a project of its own; ANGLE (GLES over
Metal) is the fallback if Apple removes GLES -- the `CLOVE_ES` code would
not change, only the context creation (risk 1).

### 2.4 Coordinates: pixels everywhere on iOS

On iOS `love_graphics_getWidth()/getHeight()`, the viewport, and every
pointer position are in **pixels** (2622 x 1206), so a script draws and
hit-tests in one space. SDL reports pointers in points; the event pump
scales them (`pointer_scale()` in fh_mainactivity.c).
`love_graphics_getDPIScale()` returns pixels per point (3) so a game can
size touch targets in points (Apple's minimum is 44 pt). Desktop keeps
reporting window sizes exactly as before.

### 2.5 Where the game is, where it may write

- `platform_init()` (src/platform/platform.c, first call of the FH main
  activity) `chdir()`s into `<App>.app/game/`. `main.fh`, `config.fh`,
  `include`s and every relative path then work exactly as on desktop.
  `CLOVE_IOS_GAME=<subdir>` runs `game/<subdir>/main.fh` instead (one app,
  many small games: the engine tests).
- **The app bundle is read-only on a device.** The simulator does *not*
  enforce that, so a game that writes next to itself works in the simulator
  and fails on a phone. Writes go to the save directory:
  `love_filesystem_getSaveDirectory(org, app)` (exists; SDL_GetPrefPath)
  -> `<container>/Library/Application Support/<org>/<app>/`, created on
  demand, trailing `/`. Check with
  `xcrun simctl get_app_container <udid> <bundle id> data`.

### 2.6 App lifecycle

SDL3 delivers `SDL_EVENT_WILL_ENTER_BACKGROUND`, `DID_ENTER_BACKGROUND`,
`WILL_ENTER_FOREGROUND`, `DID_ENTER_FOREGROUND`, `TERMINATING`,
`LOW_MEMORY`. A device kills an app that issues GL commands in the
background (the simulator does not), and iOS kills suspended apps without
warning. So (runtime worker):

- background -> stop calling `love_update`/`love_draw`/swap, pause audio,
  call `love_visible(false)`; foreground -> resume, `love_visible(true)`,
  and the first `dt` must not be the whole time spent away.
- `love_focus(false/true)` on resign/become active (already dispatched from
  SDL window focus events -- verify on iOS).
- `love_lowmemory()`, and `love_quit()` on `TERMINATING`.
- A game saves on `love_visible(false)`; it may never get another chance.

### 2.7 Touch

SDL synthesizes the mouse from the first finger, so a mouse-driven game
works today (proven). Multitouch becomes callbacks, LOVE-style, which a game
defines only if it wants them -- so a game needs **no new engine symbol** to
use them (an FH script that calls an unknown function fails to load, even
in dead code):

    love_touchpressed(t)    t = [id, x, y, dx, dy, pressure]
    love_touchmoved(t)
    love_touchreleased(t)

`id` is a small integer, stable while the finger is down; x/y in pixels.
Mouse callbacks gain a 4th element `istouch` (true when SDL synthesized the
event from a finger), so a game that handles touches itself can ignore
those.

### 2.8 Audio

mojoAL on SDL3's CoreAudio backend works unchanged (29/29 game sounds
load). SDL's iOS default session category is *Playback + mix with others*,
which ignores the silent switch; a game should use **Ambient**
(`SDL_HINT_AUDIO_CATEGORY=ambient`, to be set in `platform_init`). That,
interruptions (a call) and background pause/resume are the runtime
worker's.

### 2.9 Frame pacing

`SDL_GL_SwapWindow` does not wait for the display on iOS, so the loop spins
(240 fps in the simulator: battery and heat on a phone). To do (renderer
worker): with vsync on, `graphics_swap()` paces to the display's refresh
rate on iOS (60 Hz; no `CADisableMinimumFrameDurationOnPhone`, so no
120 Hz for now).

### 2.10 FH

FH's `os_command()` calls `system()`, which the iOS SDK declares
unavailable, so FH does not compile for iOS. The vendored copy stays
unpatched: CMake force-includes `src/platform/fh_ios_compat.h` into
`c_funcs.c` on iOS only, redirecting `system()` to a stub that fails. The
real fix is an FH upstream PR (guard `os_command` with `TARGET_OS_IPHONE`,
and `FH_OS` "iOS"); after it merges and CLove re-syncs FH, delete the shim
and its `-include`.

### 2.11 New engine API (all in `claude/ios-port` or contracted here)

| Binding / callback | State | Meaning |
|---|---|---|
| `love_window_getSafeArea()` -> `[x, y, w, h]` | **done** | area no system UI covers, pixels on iOS; whole window on desktop |
| `love_graphics_getDPIScale()` | **fixed for iOS** | pixels per point (3) |
| `love_system_getOS()` | works | `"iOS"` (SDL_GetPlatform) |
| `love_filesystem_getSaveDirectory(org, app)` | works | writable dir, trailing `/` |
| `love_touchpressed/moved/released(t)` | runtime worker | section 2.7 |
| mouse callbacks' `m[3]` = `istouch` | runtime worker | section 2.7 |
| `love_visible(bool)`, `love_lowmemory()` | runtime worker | section 2.6 |
| `love_window_setMode/setFullscreen/setPosition/...` | done | harmless no-ops on iOS |
| `love_event_quit()` | works | ends the app (tests use it); a shipped game must not offer "quit" on iOS (App Review) |

---

## 3. Open risks

1. **OpenGL ES is deprecated** by Apple (since iOS 12) though still
   shipping. Fallback: ANGLE on Metal (SDL3's UIKit backend makes EAGL, not
   EGL contexts, so this means a custom view), or a Metal/SDL_GPU renderer.
2. **No device testing.** The simulator's GLES is a software rasterizer:
   it says nothing about device performance, and it tolerates GL in the
   background and writes into the bundle, both of which a device forbids.
3. **Simulator speed**: the game runs ~12 fps at 3x in the simulator. Use
   `CLOVE_IOS_LOW_DPI=1` (one pixel per point, ~90 fps) for gameplay tests
   in the simulator, full density for screenshots of the look.
4. **Frame pacing** missing until the renderer worker lands it.
5. **MSAA off** on iOS (aliased polygon edges, mostly invisible at 3x).
   Turn it on if the game's look needs it; then screenshots via
   `glReadPixels` need a resolve first.
6. **App exit codes are not observable** through `simctl launch`; tests on
   the simulator read the console (`CLOVE_TEST_OK`, `ERROR:`).
7. **App Store items for later**: privacy manifest (PrivacyInfo.xcprivacy,
   required-reason APIs such as file timestamps), app icon set, signing
   team, `ITSAppUsesNonExemptEncryption`, no programmatic quit, FH's
   `dlopen` path (unused, but present).
8. **Lua** is not ported to iOS (`lua_mainactivity.c` does not call
   `platform_init`); only the FH backend is.
9. The FH `system()` shim (2.10) stays until FH upstream and a re-sync.
10. Simulator quirk: SDL logs "Unbalanced calls to begin/end appearance
    transitions" at launch; harmless.

---

## 4. Build and run on the simulator

Prerequisites: Xcode (27.3 here) selected with `xcode-select`, CMake >= 3.16,
an iOS simulator runtime. No signing for the simulator.

```sh
# demo, on the one booted simulator (or --device <UDID>)
platform/ios/build_ios.sh --device 1277909B-D49B-45B6-A5D7-C9CF9CB5EBC8

# a game, with environment for it (passed as SIMCTL_CHILD_*), attached to
# its console
platform/ios/build_ios.sh --game ~/Programming/gamedev/StuckInTheBox \
    --device <UDID> --console STUCK_START=arena STUCK_AUTOPLAY=1 CLOVE_IOS_LOW_DPI=1

# screenshot of whatever is on the simulator
xcrun simctl io <UDID> screenshot out.png

# where the app's writable files are
xcrun simctl get_app_container <UDID> org.clove.app data
```

The first configure takes ~3.5 minutes (Xcode generator); later builds are
incremental and the game is re-copied every time. Build directory default:
`build-ios-sim/` (gitignored). By hand:

```sh
cmake -S . -B build-ios-sim -G Xcode -DCMAKE_SYSTEM_NAME=iOS \
  -DCMAKE_OSX_SYSROOT=iphonesimulator -DCMAKE_OSX_ARCHITECTURES=arm64 \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=16.0 -DSTATIC_LIB=OFF \
  -DCLOVE_IOS_GAME_DIR=/path/to/game
cmake --build build-ios-sim --config Release --target clove
xcrun simctl install <UDID> build-ios-sim/Release-iphonesimulator/CLove.app
xcrun simctl launch --console-pty <UDID> org.clove.app
```

Input in the simulator: clicks are touches; the Mac keyboard is a hardware
keyboard (arrow keys etc. reach `love_keypressed`); the iOS Simulator MCP
tool can tap, swipe and do two-finger paths.

Simulator rules for agents: use only the simulator your brief names; boot
it only if it is not booted, and shut down only what you booted.

---

## 5. The work after the spike

Four workers, in parallel. Engine workers branch from `claude/ios-port` and
push `claude/ios-<name>`; each owns the files listed and touches no others.
Shared documents: in this file each worker edits only its own section
below; in SKILLS.md only the subsection named in its brief. Nobody edits
`.github/workflows/check.yml` (another agent owns it).

| Worker | Branch | Owns |
|---|---|---|
| ios-build | `claude/ios-build` | CMakeLists.txt, platform/ios/**, .github/workflows/ios.yml, .gitignore |
| ios-render | `claude/ios-render` | src/graphics/**, src/include/{gl,graphics,list_shaders,shader,canvas,image,font,batch,...}.h, src/error/**, src/fhapi/graphics*.c |
| ios-runtime | `claude/ios-runtime` | src/fh_mainactivity.c, src/main.c, src/platform/**, src/filesystem/**, src/audio/**, src/mouse.c, src/keyboard.c, src/system.c, new src/touch.c + src/include/touch.h, src/fhapi/{mouse,filesystem,system,event,config,audio,touch}.c(+.h), tests/fh (new tests), the FH upstream PR |
| game-mobile | (no commits) | the StuckInTheBox folder |

Each worker has its own simulator and bundle id, so installs, launches and
screenshots never pick up another worker's app. Boot yours if it is not
booted and shut it down when you are done; the iPhone 17 Pro was already
booted and stays so.

| Worker | Simulator (UDID) | Bundle id |
|---|---|---|
| ios-build | iPhone Air (1345021A-8A78-4AB0-BF7B-C96274CA05B7) | org.clove.build |
| ios-render | iPhone 17 Pro Max (BE762781-CCFF-4C79-B479-8EF45E7C07B8) | org.clove.render |
| ios-runtime | iPhone 17 (AC4F5FA7-A2B2-4071-9FD8-FE99C1AACD00) | org.clove.runtime |
| game-mobile | iPhone 17 Pro (1277909B-D49B-45B6-A5D7-C9CF9CB5EBC8) | org.clove.stuckinthebox |

Integration: the three engine branches touch disjoint files, so they merge
into `claude/ios-port` in any order (suggested: build, render, runtime);
SKILLS.md and this file only conflict if someone edits outside their
section. The game only uses engine API that is already on `claude/ios-port`
or that the engine calls back (`love_touch*`, `love_visible`), so it loads
on every one of those branches.

### Status

#### ios-build
Not started.

#### ios-render

**Done** on `claude/ios-render` (from `claude/ios-port`). Verified on the
iPhone 17 Pro Max simulator (2868 x 1320 px, 3x, iOS 26.2); desktop
unchanged (below).

**1. Frame pacing.** With vsync on (the default), `graphics_swap()` waits on
iOS for a deadline one display period after the previous swap
(`SDL_DelayPrecise`), then presents. The period is the window's display
refresh rate from SDL (`SDL_GetCurrentDisplayMode(...)->refresh_rate`, 60 if
unknown), capped at 60 on an iPhone unless Info.plist sets
`CADisableMinimumFrameDurationOnPhone` (iOS caps a phone at 60 without it,
even a 120 Hz one); an iPad keeps its rate. A frame late by under half a
period keeps the schedule, a later one restarts it (no burst after a long
frame or a return from the background). `love_window_setVsync(false)`:
unpaced. The vsync state is tracked by the engine because SDL cannot set a
swap interval on iOS. Note: `CLOVE_SCREENSHOT` runs turn vsync off
(`fh_mainactivity.c`), so they run as fast as they can.

| fps, simulator, 3x unless noted | before | after |
|---|---|---|
| demo (platform/ios/demo) | 195 | **60** |
| probe scene | 87 (1x: 440) | **60** (1x: 60); 86-89 with vsync off |

**2. OpenGL ES 3.0 audit.** Every GL call and enum the engine reaches under
`CLOVE_ES` checked against ES 3.0:
- Image formats (`R8`/`RG8` + swizzles, `RGB8`, `RGBA8`, the `#ifndef
  CLOVE_WEB` branch -- the `#else` one is WebGL's, which has no swizzles),
  canvases (unsized `RGBA`), font pages (`RGBA8` + `glTexSubImage2D`), SVG
  uploads, unsigned-byte/-int indices, `glReadPixels(RGBA, UNSIGNED_BYTE)`:
  all valid ES 3.0. 1-, 2-, 3- and 4-channel PNGs draw the same pixels on
  desktop and iOS (scratch check).
- **Wide lines**: ES only has to draw 1 px lines; the simulator reports
  `GL_ALIASED_LINE_WIDTH_RANGE` 1..64 but its wide lines have notches at
  every corner and gaps round a circle. On ES every line wider than 1 is now
  triangles with mitred joins (limit 4x), widened in window space so the
  width stays in framebuffer pixels whatever the transform -- glLineWidth's
  meaning -- on screen and in canvases. Desktop core profiles draw all
  lines 1 px (macOS: range 1..1, `GL_INVALID_VALUE` for anything wider), so
  **the game's rings (`setLineWidth` 2-4) are thicker on iOS than on
  desktop**; giving desktop the triangle path would change desktop pixels,
  so that is the owner's call.
- **Points**: ES sizes `GL_POINTS` only from `gl_PointSize`; the ES vertex
  footer writes 1.0.
- **gltools level 0**: exact now -- `graphics_Texture_setFilter(tex, filter,
  w, h)` takes the uploaded size from the caller on ES (desktop still asks
  GL). Found on the way, on every platform: `glGenerateMipmap` ran while
  `GL_TEXTURE_MAX_LEVEL` was 0, so `love_image_setMipmapFilter()` turned an
  image **black**; fixed (max level first), and vector art rebuilds its
  chain after a re-rasterization.
- **Glyph pages** grow (powers of two from 128) to fit the face's biggest
  glyph: from ~90 px a glyph did not fit a 128 x 128 page and never drew
  (`GL_INVALID_VALUE`) -- 30 pt on a 3x phone. All platforms.
- **Shaders**: GLSL ES 3.00 preamble with highp float/int in both stages, so
  a uniform declared in both links. User shaders work (`test_render_shader`)
  as long as they do not rely on implicit int -> float conversion (ES
  refuses `float x = 1;`); a failed ES compile now prints that hint. Found:
  `love_shader_send(s, name, [4 numbers])` sent every vec4 as a mat2 (GL
  refused it); it now goes by the uniform's declared type. Geometry always
  draws with its own plain-colour shader (pre-existing, documented).
- Canvases have their own VAO (their quad setup landed on whatever VAO was
  bound and drawing relied on the default-VAO fallback).
- `glGetError` only in a debug path: **`CLOVE_GL_DEBUG=1`** prints the GL
  limits at start and every error with where it was found (end of frame,
  uploads, canvas, shader). Simulator: `OpenGL ES 3.0 APPLE-23.0.2`, "Apple
  Software Renderer", max texture 4096, max samples 9.
- **Tests inside the app**: all 85 engine tests (80 old + 5 new
  `test_render_*`) pass in the app at 3x with `CLOVE_GL_DEBUG=1`, no GL
  errors, run one by one with `CLOVE_IOS_GAME=t/<test>`; the graphics ones
  also at 1x (`CLOVE_IOS_LOW_DPI=1`) and with `CLOVE_IOS_MSAA=4`.

**3. MSAA: off**, decided. Measured on the game (arena autoplay, unpaced):
3x 9.1 -> 2.3 fps with 4x MSAA, 1x 72 -> 19 fps (-75% both). The simulator's
software rasterizer exaggerates it (tile GPUs resolve MSAA cheaply), but:
at 3x an aliased edge is a third of a point, and a game that draws into a
canvas -- Stuck in the Box does -- gets nothing from the window's samples.
`CLOVE_IOS_MSAA=4` turns it on to judge on a device; captures then resolve
the MSAA framebuffer into SDL's resolve FBO first (verified: correct
picture, no GL errors).

**4. HiDPI.** `love_window_getDesktopDimension()` is pixels on iOS (2868 x
1320, = the window; points x 1 with `CLOVE_IOS_LOW_DPI`). All size getters
agree (`test_render_dimensions`). The error screen scales fonts/frame by the
DPI on mobile, lays the text out in the safe area, says "tap to copy / drag
to scroll" (a tap copies, a drag scrolls; no "quit"), and stops drawing
between `WILL_ENTER_BACKGROUND` and `DID_ENTER_FOREGROUND` (CPU 43% -> 1% in
the background, drawing again on return). No window-icon warning on mobile.

**5. Rotation** landscape-left <-> landscape-right (MCP rotate): the viewport
stays full screen, drawing continues at 60 fps, a tap after the turn lands on
its pixel (tap at 1000,500 pt -> 1829,914 px). The safe area does **not**
change: iOS reports equal left/right insets (62 pt = 186 px each side, 20 pt
bottom) in both landscapes, wherever the Dynamic Island is, so a layout in
the safe area is already right after a turn. SDL re-reads it each call.

**6. Screenshots on iOS.** A relative `CLOVE_SCREENSHOT` /
`love_graphics_captureScreenshot` / `love_image_save` path is written to the
app's Documents folder; loading an image by a relative name looks there when
the game has no such file. Recipe (deterministic: two runs byte-identical):

    platform/ios/build_ios.sh --game <game> --device <UDID> --bundle-id <id> \
        CLOVE_SCREENSHOT=arena600.png CLOVE_SCREENSHOT_FRAME=600 \
        STUCK_START=arena STUCK_AUTOPLAY=1 STUCK_SEED=1 STUCK_MUTE=1
    # wait until it exists, then:
    cp "$(xcrun simctl get_app_container <UDID> <id> data)/Documents/arena600.png" .

Frame 600 of the arena on iOS shows the same game state as desktop frame
600 (score, zombies, player position), scaled into 2868 x 1320 (3x) or
956 x 440 (`CLOVE_IOS_LOW_DPI=1`), no GL errors.

**7. Performance.** Removed on every draw: the `GL_VERTEX_ARRAY_BINDING`
query (ES path; desktop keeps its fallback), a second unused one (all),
the `GL_CURRENT_PROGRAM` query (debug-only now), and a `glBufferData`
re-upload of each image's unit quad (all). In the simulator the difference
is lost in the noise (6000 draws/frame: 96-112 fps before, 102-115 after):
its software GL does not stall on glGet. They are the known stalls on
device drivers. What still costs per draw: `glUseProgram` and all six
uniforms are re-sent on every draw, and every sprite is its own draw call --
batching state (current program, uniforms dirty flags) is the next win.

**8. If Apple removes OpenGL ES: ANGLE on Metal.** The drawing code under
`CLOVE_ES` would not change (ANGLE implements ES 3.0 fully on Metal; the
same GLSL ES 3.00 shaders, translated to MSL by ANGLE). What changes:
- Context: SDL3's UIKit backend only makes EAGL contexts. CLove would create
  the window with `SDL_WINDOW_METAL`, take `SDL_Metal_CreateView()` /
  `SDL_Metal_GetLayer()`, and make an EGL display (ANGLE's Metal platform),
  config (RGBA8, depth/stencil, `EGL_SAMPLES` for MSAA), window surface on
  the `CAMetalLayer` and context itself, in `graphics.c`; swap with
  `eglSwapBuffers`, vsync with `eglSwapInterval` (keep the pacer as a cap).
  No vendored-SDL patch needed.
- The window framebuffer is 0 again (`graphics_getDefaultFramebuffer()`
  already abstracts it), no SDL FBO, no resolve FBO.
- `gl.h`: ANGLE's `<GLES3/gl3.h>` / `<EGL/egl.h>` instead of
  `<OpenGLES/ES3/gl.h>`.
- Build (ios-build): ANGLE's `libEGL` / `libGLESv2` as xcframeworks (built
  with gn, ~10-15 MB per arch), linked, embedded in `Frameworks/` and
  signed.
- Cost: more CPU per draw (validation + translation), so the per-draw state
  work above matters more; shader compiles slower on first use. The
  simulator would get GPU-backed Metal instead of the software GLES.
Estimate: a few days in `graphics.c`/`gl.h` plus the build plumbing. The
alternative, an SDL_GPU or Metal renderer, rewrites `src/graphics`.

**Desktop**: the four Stuck in the Box shots (arena 600/3600 autoplay seed 1,
title 120, options 120) are byte-identical to the unmodified engine's, on a
frozen copy of the game (the game folder changes under us); every shot exited
0; the desktop error screen capture is identical; the suite passes (85).
Behaviour that did change on desktop, all bug fixes outside the game's
shots: mipmapped images no longer draw black, `love_shader_send` with 4
numbers sets a vec4, glyphs of fonts above ~90 px draw.

**For other workers:**
- ios-runtime: **SDL3 does not queue `SDL_EVENT_WILL_ENTER_BACKGROUND`,
  `DID_ENTER_BACKGROUND`, `WILL/DID_ENTER_FOREGROUND`, `TERMINATING`,
  `LOW_MEMORY`** -- only event watchers (`SDL_AddEventWatch`) see them, in
  the call that pumps events. A `switch` in the `SDL_PollEvent` loop of
  `fh_mainactivity.c` never sees them (section 2.6 needs a watcher; the error
  screen has one). Each arrives **twice** (SDL's scene delegate and its
  notification observer both send it). The pacer needs nothing on return
  from the background (it restarts its schedule).
- ios-runtime: launched with `simctl launch --console-pty`, the app got an
  `SDL_EVENT_QUIT` when the simulator rotated (simctl's pty forwarding a
  signal, it seems; not without `--console-pty`). The game loop ignores
  QUIT on iOS; anything else that honours it should know.
- ios-build: an in-app test runner would make `platform/ios` testable in
  CI. The one used here (a scratch script, not in git) bundles each
  `tests/fh/*.fh` with `assets/` and `packages/` as `game/t/<name>/`,
  launches it with `CLOVE_IOS_GAME=t/<name>` and reads `CLOVE_TEST_OK` /
  `ERROR` from the console. Info.plist: add
  `CADisableMinimumFrameDurationOnPhone` only if 120 Hz on ProMotion phones
  is wanted (the pacer follows it).
- game-mobile: with vsync on (the default) the game is paced to at most 60
  fps. In the simulator it is fill-bound at 3x (~9 fps on the Pro Max) and
  runs ~72 fps unpaced at 1x, so 60 paced.

#### ios-runtime
Not started.

#### game-mobile
Not started.
