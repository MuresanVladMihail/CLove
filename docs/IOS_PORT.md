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
Branch `claude/ios-build` (from `claude/ios-port`). Owns CMakeLists.txt,
platform/ios/**, .github/workflows/ios.yml, .gitignore.

**Done**

- Names: `CLOVE_IOS_APP_NAME` (bundle + executable, letters/digits/`._-`,
  checked) and `CLOVE_IOS_DISPLAY_NAME` (CFBundleDisplayName, spaces fine;
  `build_ios.sh --display-name`).
- App icon: `CLOVE_IOS_ICON` / `--icon`, default `<game>/icon.png`, else
  `platform/ios/icon.png` (CLove's heart, from opt/icon.png).
  `platform/ios/make_icon.swift` makes the one 1024x1024 opaque PNG of an
  AppIcon set: an icon smaller than that is scaled by a whole factor,
  nearest-neighbour, centred (32x32 -> x32, crisp); a bigger one is scaled
  down smoothly; transparency is flattened onto `CLOVE_IOS_ICON_BACKGROUND`
  (App Store icons have no alpha). actool (Xcode's resources phase) makes
  every other size and adds CFBundleIcons.
- Launch screen: `CLOVE_IOS_LAUNCH_COLOR` / `--launch-color` (default
  000000) as a generated `LaunchScreen.storyboard` (`UILaunchStoryboardName`
  replaces the empty `UILaunchScreen` dict of section 2.1). The asset-catalog
  way (`UILaunchScreen` + `UIColorName`) rendered **black** on the iOS 26.2
  simulator with Xcode 27.3, in light and dark mode, though the colour was in
  Assets.car; the storyboard shows the colour, and SDL keeps a copy of it up
  until the first event pump. Proof (a launch recorded with ff00ff):
  `/private/tmp/claude-501/s/365729466569/scratchpad/ios/ib_shots/launch_screen_ff00ff_frame.png`.
- Info.plist: `ITSAppUsesNonExemptEncryption` false (FH's crypto is bcrypt +
  md5 hashing, src/net has no TLS), landscape only, full screen, status bar
  hidden, no `CADisableMinimumFrameDurationOnPhone`. `UIDeviceFamily` now
  comes only from `TARGETED_DEVICE_FAMILY` (Xcode warned about both).
- Game bundling: `platform/ios/bundle_game.sh` (post-build) mirrors the game
  into `<App>.app/game/`, reads `.cloveignore` at build time, always leaves
  out `.git*`, `.svn`, `.hg`, `.DS_Store`, `.cloveignore`, and removes from
  the bundle what became ignored (`--delete-excluded`).
- Device build without signing: `build_ios.sh --sdk iphoneos` (build dir
  `build-ios-device/`) compiles and links arm64 iphoneos with
  `CODE_SIGNING_ALLOWED=NO`: `Mach-O 64-bit executable arm64`, platform IOS,
  minos 16.0, not signed. An unsigned `xcodebuild archive` also works and
  puts the app (with game/, icon, storyboard) in `Products/Applications`.
- Configure time: a first configure took ~4.5 min because SDL3 asks ~180
  questions and each is a separate Xcode build (~1.4 s; measured with
  `cmake --profiling-output`: 257 s of 263 s in `try_compile`). Their iOS
  answers are recorded in `platform/ios/sdl_preseed.cmake` and loaded before
  SDL (`CLOVE_IOS_SDL_PRESEED`, ON). A first configure now takes ~9 s; the
  generated SDL_build_config.h (Release and Debug) and the compile flags of
  every Xcode target are identical to a configure that ran the checks, and
  the simulator and device SDKs give identical answers. A fresh device
  configure + full build: 20 s on this Mac.
- SDL3 subsystems CLove does not use are off on iOS (camera, GPU, render,
  vulkan, dialog, tray); video/GL ES, audio, events, joystick, gamepad,
  haptic, sensor, power and HIDAPI stay.
- Test runner: `platform/ios/run_tests_sim.sh` (below). **80/80 pass** on
  the iPhone Air simulator (iOS 26.2), two full runs in a row; skip list
  (`platform/ios/tests_skip.txt`) is empty. Failure detection checked with
  throwaway tests: a script error in a test_*, a test that never finishes
  (timeout), an xfail_* that passes.
- CI: `.github/workflows/ios.yml` (macos-15): simulator build (demo),
  unsigned device build, simulator picked or created
  (`platform/ios/ci_simulator.sh`), a two-test smoke run with both consoles
  printed, the whole suite, demo screenshot + test logs as the
  `ios-simulator` artifact. The runner has Xcode 16.4 (iOS 18.5 SDK) and an
  iOS 26.2 simulator: both builds pass there with the preseed recorded on
  Xcode 27.3, and the suite passed 80/80 (~7 s a test: ~10 min; the
  simulator's first boot ~1.5 min). Run
  https://github.com/MuresanVladMihail/CLove/actions/runs/50140076380 got
  that far before a newer push cancelled it; the run on the final commit is
  in the ios-build report.
- Stuck in the Box (a scratch copy, the game folder untouched) built with
  `--name StuckInTheBox --display-name "Stuck in the Box"`: 109 files, 14 MB
  in the app with the .cloveignore below (67 MB folder); home screen shows
  the crisp pixel-art box icon; title and arena autoplay run.

**How to**

```sh
# a game, with its name, icon and launch colour, on your simulator
platform/ios/build_ios.sh --game ~/Programming/gamedev/StuckInTheBox \
    --name StuckInTheBox --display-name "Stuck in the Box" \
    --launch-color 000000 --bundle-id org.clove.stuckinthebox \
    --device <UDID> STUCK_START=arena STUCK_AUTOPLAY=1 CLOVE_IOS_LOW_DPI=1

# unsigned device build (compile + link check)
platform/ios/build_ios.sh --sdk iphoneos

# the FH test suite on a simulator (logs: build-ios-sim/tests-logs/)
platform/ios/run_tests_sim.sh --device <UDID> --bundle-id org.clove.build
platform/ios/run_tests_sim.sh --device <UDID> --no-build test_window   # one test
```

A game's `.cloveignore` (rsync exclude patterns: `/x` anchors to the game's
root, `x/` matches directories only, `#` comments). Recommended for Stuck in
the Box:

```
/dist/
/shots/
/docs/
/tools/
/README.md
/settings.json
/highscore.json
```

Signing, later (nothing is signed today; needs the owner's Apple ID and
team):

```sh
# a signed device build: Xcode signs automatically with that team and may
# create the provisioning profile (-allowProvisioningUpdates)
platform/ios/build_ios.sh --sdk iphoneos --team <TEAMID> --bundle-id <real id>
# an archive for TestFlight / the App Store, then export it from Xcode's
# Organizer or with xcodebuild -exportArchive -exportOptionsPlist ...
xcodebuild -project build-ios-device/clove.xcodeproj -scheme clove \
    -configuration Release -destination generic/platform=iOS \
    -archivePath CLove.xcarchive -allowProvisioningUpdates archive
```

CMake knobs: `CLOVE_IOS_TEAM_ID` (empty = `CODE_SIGNING_ALLOWED=NO`; set =
`CODE_SIGN_STYLE=Automatic`, `DEVELOPMENT_TEAM`),
`CLOVE_IOS_CODE_SIGN_IDENTITY` (default "Apple Development"),
`CLOVE_IOS_VERSION` / `CLOVE_IOS_BUILD` (`--version`, `--build-number`;
TestFlight needs a new build number per upload).

After an Xcode/SDK upgrade or an SDL re-vendor: `platform/ios/update_sdl_preseed.sh`
(~4 min, real checks) and review the diff of `sdl_preseed.cmake`.

**How the test runner decides.** One app (`CLoveTests`), every test a
sub-game `game/<name>/` with assets/ and packages/, launched with
`CLOVE_IOS_GAME=<name> CLOVE_NO_ERROR_SCREEN=1` under `--console-pty`.
test_* pass: `CLOVE_TEST_OK` and no `ERROR:` line; xfail_* pass: `ERROR:`
and no marker. A run stops 0.5 s after its first marker, at the timeout
(default 60 s), or when the app dies by itself (crash: no marker).

**For the other workers (engine files I did not touch)**

- ios-runtime, `src/main.c` (or `fh_mainactivity.c`): on iOS the process
  does not exit when the game ends. SDL3's UIKit delegate deliberately does
  not call `exit()` after `SDL_main` returns
  (`SDL_uikitappdelegate.m`, `postFinishLaunch`, the commented-out
  `exit(exit_status)`), so after `love_event_quit()` or a script error the
  app sits there with no window. Suggest: on `CLOVE_IOS`, `exit(code)` after
  the main activity returns (stdout flushed first). Then
  `simctl launch --console-pty` returns by itself and the runner needs no
  kill; the exit code itself still does not reach simctl, so printing it
  (e.g. a last line `CLOVE_EXIT <code>`) would let the runner check it as
  run_tests.sh does. The runner works either way.
- ios-runtime: SDL turns SIGTERM into a quit event, so an app in its game
  loop survives `kill`; harmless for players, noted for tooling.
- ios-runtime / ios-render: every launch prints
  `Warning: Could not load window icon: icon.png` (`graphics_loadAndSetIcon`
  in `fh_mainactivity.c`); iOS windows have no icon (the app icon is set at
  build time), so it could be skipped on `CLOVE_IOS`.
- No test failed because of an engine bug, so nothing else to hand over.

**Game worker (game-mobile)**

- Put the `.cloveignore` above in the game folder.
- `assets/music_arena.wav`, `music_shop.wav`, `music_title.wav` (5.2 MB) are
  referenced only by `tools/check_atlas.py`, not by the game (it streams the
  .ogg files): if they are leftovers, `/assets/music_*.wav` in .cloveignore
  takes the app from 14 MB to ~9 MB.
- The home screen squeezes "Stuck in the Box" (it fits, with tight letter
  spacing, on the iPhone Air); a shorter display name would read better.
- `icon.png` at the game's root is what the app icon is made from (scaled
  32x to 1024, on black).

**Left / risks**

- Section 2.1 still describes the empty `UILaunchScreen` dict and section 4
  the ~3.5 min first configure; both are outdated by this branch (not my
  sections: the architect may want to update them when merging).
- The preseed was recorded with Xcode 27.3; CI runs another Xcode. If an
  answer differs there, SDL would use or miss a libc function (a compile
  error at worst). `CLOVE_IOS_SDL_PRESEED=OFF` brings back the real checks.
- App Store items still open: PrivacyInfo.xcprivacy; SDL's HIDAPI links
  CoreBluetooth, which App Store Connect may answer with a missing
  `NSBluetoothAlwaysUsageDescription` warning; dark/tinted icon variants
  (optional); dSYMs (Release is built without `-g`).

#### ios-render
Not started.

#### ios-runtime
Not started.

#### game-mobile
Not started.
