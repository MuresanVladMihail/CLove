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
Not started.

#### ios-runtime
Done, on branch `claude/ios-runtime`. FH upstream PR:
https://github.com/MuresanVladMihail/FH/pull/28 (open, not merged).

**Contract (2.6, 2.7, 2.11): implemented as written.** The additions and the
places where behaviour goes beyond the contract are listed under
"Deviations and additions" below. None of them removes or renames anything the
game worker codes against.

What is in the engine:

- **Touch** (`src/touch.c`, `src/include/touch.h`, `src/fhapi/touch.c`):
  `love_touchpressed/moved/released(t)`, `t = [id, x, y, dx, dy, pressure]`.
  `id` is an integer, the lowest free one starting at 1, and stays the same
  while the finger is down. x/y/dx/dy are in the pixels of
  `love_graphics_getWidth/Height` (SDL's 0..1 times the window size, rounded
  to 1/100 px). A cancelled finger is released. Polling:
  `love_touch_getTouches() -> [[id, x, y, pressure], ...]` and
  `love_touch_getPosition(id) -> [x, y] | null`. Mouse callbacks get
  `m[3] = istouch` (`which == SDL_TOUCH_MOUSEID`), and SDL still turns the
  first finger into the mouse. Trackpad fingers (SDL's indirect touch
  devices) are ignored. `CLOVE_MOUSE_TOUCH=1` sets
  `SDL_HINT_MOUSE_TOUCH_EVENTS`.
- **Lifecycle** (`src/platform/lifecycle.c`): SDL3 does **not** queue the
  app events. It only hands them to event watchers, from inside the UIKit
  callback, so an `SDL_AddEventWatch` is the only way to see them. The
  watch sets the background flag straight away (from any thread). It runs
  the handler on the spot when the main loop is inside `SDL_PollEvent`,
  which is where UIKit delivers these on iOS; otherwise it queues the event
  for the next frame. While in the background the loop blocks in
  `SDL_WaitEventTimeout` (no `love_update`/`love_draw`/swap/GL). A
  resize that arrives meanwhile waits until the app is back. `glFinish()`
  runs on entering the background. Audio: `alcSuspendContext` stops mojoAL's
  mixer, so every source keeps its sample position, and `alcProcessContext`
  starts it again (no mojoAL patch). Touches still down are released. The
  first `dt` back is the last ordinary frame's (1/60 s if there was none),
  never the time away and never 0. Order: leaving `love_focus(false)`,
  `love_visible(false)`; back `love_visible(true)`, `love_focus(true)`.
  `LOW_MEMORY` calls `love_lowmemory()` and then FH's collector.
  `TERMINATING` calls `love_quit()` once and ignores its veto.
- **SDL on iOS sends every transition twice** (the UIScene delegate *and*
  the UIApplication notifications both call `SDL_OnApplication*`). The watch
  keeps a phase (active / inactive / background) and drops repeats, and
  `love_focus` is called only when the focus actually changes, so a script
  hears each change once. The first simulator run, before this, logged
  `love_visible(false)` twice.
- **Audio session:** `platform_init` sets `SDL_HINT_AUDIO_CATEGORY=ambient`
  before the device opens: the silent switch mutes the game and it mixes with
  the player's music. An environment variable still wins
  (`SIMCTL_CHILD_SDL_AUDIO_CATEGORY=playback`). Interruptions (a call, an
  alarm) are SDL's: `SDL_coreaudio.m` pauses the AudioQueue when the
  interruption begins and restarts it when it ends or the app becomes
  active. The simulator cannot simulate a call, so that path is read from
  SDL's code, not tested.
- **Saves:** `c.identity` / `c.organization` in `config.fh` name
  `SDL_GetPrefPath(organization, identity)` and make it the PhysFS write
  directory, mounted ahead of the game for reading. On iOS that directory
  is set up before `main.fh` runs even without them (defaults `CLove` /
  `myGame`), and `setIdentity(name)` means `identity = name`. On desktop the
  old `~/<name>` path stays as it was.
  `love_filesystem_getSaveDirectory()` with no arguments returns that
  directory. The argument form is unchanged.
- **Quit:** `love_event_quit()` works on iOS and the process now ends (see
  below). `love_system_getOS()` is `"iOS"`.

Deviations and additions (beyond the 2.11 table), all iOS-only or opt-in
unless noted:

1. **`main()` calls `exit(code)` on iOS** (`src/main.c`). SDL3's UIKit
   glue does not exit when `SDL_main` returns (its `exit()` is commented
   out), so after `love_event_quit()` the app stayed alive with no window: a
   black screen for a player, and no end for a test. Now the process ends
   with the game's exit code, so `launchctl list` shows a test finishing.
2. **stdout is line-buffered on iOS** (`setvbuf` in `platform_init`), so
   `simctl launch --stdout=<file>` gets `println` output as it happens
   instead of at exit.
3. **`love_filesystem_read()` of a missing file returns `null`** on every
   platform. Before, it passed a NULL buffer to `fh_new_string()` and
   crashed, which is what any game reading its save on the first run would
   hit. This is a desktop change, but only to a path that used to crash.
4. **`love_focus` on iOS comes from the lifecycle** (scene resigns or
   becomes active), not only from SDL's window focus events. SDL does send
   those on iOS (through `SDL_SetKeyboardFocus`, verified), but they are
   queued, and the `FOCUS_LOST` would reach the script after
   `love_visible(false)`. The queued copy is then a no-op because of the
   once-per-change rule.
5. **`pressure` is 1 when the screen reports 0** (most screens and the
   Simulator), LÖVE's rule. A release reports the finger's last pressure.
6. **An error in `config.fh`'s `love_config` now stops the game right
   away** (error screen, exit 1). Before, the return value was ignored and
   the game ran on with `fh_running` false. Exit code 1 either way.
7. `love_touch_getTouches()` / `love_touch_getPosition()` are new bindings
   (in the brief, not in the 2.11 table). The game does not need them.

Verified:

- Desktop (macOS): the suite passes, 84 tests including the four new ones
  (`test_touch_events`, `test_lifecycle_background`,
  `test_lifecycle_terminate`, `test_save_directory`). The
  `-DCLOVE_TEST_INPUT=ON` fixture scenarios pass too:
  `CLOVE_TEST_INPUT=touch` (6 finger events, id reuse, cancel, polling,
  istouch true/false), `lifecycle` (background, then foreground 400 ms
  later from a timer thread, each transition sent twice: one callback per
  change, no update or draw while away, 0.41 s waited, first dt 1/60) and
  `terminate`, plus the old `buttons` one. Stuck in the Box
  `tools/shot.sh` (arena, autoplay, seed 1, 3600 frames) exits 0 and its
  PNG is **byte-identical** (`cmp`) to the one from an engine built from
  `origin/claude/ios-port`.
- iPhone 17 simulator (iOS 26.2), scratch probe game, console logs:
  - A two-finger `touch2_path` reached the script as ids 1 and 2 at the
    right pixels (tap point 600,300 → 1003,502 on 2622x1206), with motion
    deltas. The mouse copy of finger 1 had `istouch` true. A screenshot
    taken mid-gesture shows both fingers from `getTouches()`.
  - The Mac keyboard (hardware keyboard) gave `love_keypressed`
    `["left",...]` and `["a",...]`.
  - Background through Settings and back: same pid (78141). Log:
    `focus false`, `visible false draws=3795 frames=3795 tell=0.954`, 8 s
    away, `visible true draws=3795 frames=3795 tell=0.954`, first dt 0.016,
    `focus true`: no update and no draw while away, and the audio position
    did not move, then advanced again.
  - Saves: `probe_save.json` ("launches" counter, read back on every launch)
    and `probe_log.txt` are in
    `<container>/Library/Application Support/CLoveRuntime/runtime_probe/`.
    `find <App>.app -newer <marker>` lists nothing. They survived reinstalls.
  - All 84 engine tests (`test_*` and `xfail_*`) pass inside the app, one
    launch each with `CLOVE_IOS_GAME=<test>`, verdict read from the console,
    and every process ended by itself.
- Not verifiable here: `TERMINATING` (`simctl terminate` kills without
  `applicationWillTerminate`; desktop fixture only); `LOW_MEMORY` (no CLI
  to simulate it, and the Simulator's menu acts on whichever device is in
  front, which may be another worker's; desktop fixture only); a game
  controller (no hardware. SDL's MFi backend is compiled in and
  `SDL_INIT_GAMEPAD` succeeds); interruptions (no call in the Simulator).

Open issues found on the way (not fixed, outside this worker's scope or
needing a decision):

- **FH joystick callbacks never fire, on any platform.**
  `joystick_buttonDown/Up` (src/joystick.c) only call the Lua callbacks.
  `fh_joystick_pressed/released` exist but nothing calls them. On top of
  that, `joystick_added` keeps a single slot and never updates the count,
  so a controller connected after launch (the usual case for Bluetooth on
  iOS) is not counted. Stuck in the Box polls instead and stays
  keyboard-only with more than one pad. Fixing it changes desktop behaviour
  (the game's `love_joystickpressed` would start firing), so it needs its
  own change.
- `love_audio_tell()` reports half the time for a 22050 Hz mono WAV (0.51
  after 1.0 s, with the baseline engine too). It is probably in the mojoAL
  offset backport or the WAV path. Not iOS-specific.
- `CLOVE_IOS_LOW_DPI` is checked for presence, so `=0` also turns it on
  (graphics.c, ios-render).

Changes needed in files this worker does not own:

- **src/error/error_screen.c** (ios-render): its loop draws every 16 ms,
  so it would draw in the background and a device would kill the app.
  Before `draw()`, add
  `if (lifecycle_inBackground()) { SDL_WaitEventTimeout(&event, 250); continue; }`
  (`#include "../platform/lifecycle.h"`; the watch stays installed until
  `clove_finish`). On iOS it also needs a tap to close (there is no Escape
  key).
- **tools/check.sh**: run the new fixture scenarios with the
  `CLOVE_TEST_INPUT` build. For each `sc:test` in
  `touch:test_touch_events lifecycle:test_lifecycle_background
  terminate:test_lifecycle_terminate`, copy `tests/fh/<test>.fh` to a
  scratch dir as `main.fh`, run `CLOVE_TEST_INPUT=<sc> "$bin"` there, and
  require exit 0 plus `CLOVE_TEST_OK`. The plain suite already runs these
  tests without events.
- **tests/README.md**: add the four tests to the table.
- **.github/workflows/ios.yml** (ios-build): the runner idea above (bundle
  the tests as subdirectories, one launch each with
  `SIMCTL_CHILD_CLOVE_IOS_GAME=<test>` and `--stdout=<container>/tmp/x.log`,
  wait for the pid to leave `launchctl list`, grep `CLOVE_TEST_OK`) gives
  CI a real iOS test run now that the process ends.
- After FH PR #28 merges and CLove re-syncs FH: delete
  `src/platform/fh_ios_compat.h` and its `-include` in CMakeLists.txt.

#### game-mobile
Not started.
