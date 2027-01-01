# CLove on iOS

The plan, the decisions behind it and the state of the port of CLove (and of
the FH game *Stuck in the Box*) to iPhone and iPad. First target: the iOS
Simulator. Later, not now: real devices, TestFlight, the App Store.

Desktop (macOS, Windows, Linux) must keep working exactly as before. Every
iOS difference in the engine is behind `CLOVE_IOS` / `CLOVE_ES` /
`CLOVE_MOBILE` or `if(IOS)` in CMake, and the desktop test suite runs on
every commit (pre-commit hook).

Base branch for all iOS work: **`claude/ios-port`**. The three engine
branches (ios-build, ios-render, ios-runtime) and master (81edb3ec, then
62998c79, 7abf282f and 0f1ac85c) are merged into it; see "Integration" under
Status (section 5).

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
  and the app exits when the script calls `love.event.quit()`.
- Background (open Settings) and back: same process, drawing resumes.

Proof screenshots (scratchpad, not in git):
`/private/tmp/claude-501/s/365729466569/scratchpad/ios/spike_ios_simulator.png`
(demo with a tap), `.../stuck_arena.png` (the game).

Measured numbers worth remembering:

| What | Value |
|---|---|
| Safe area, iPhone 17 Pro landscape | x 186, y 0, w 2250, h 1146 of 2622 x 1206 px (62 pt each side, 20 pt home indicator) |
| Pixel density | 3 (`love.graphics.getDPIScale()`) |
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
- `platform/ios/Info.plist.in`: landscape by default (2.15), `UIRequiresFullScreen`,
  status bar hidden, a generated `LaunchScreen.storyboard` in the launch
  colour (without a launch screen iOS runs the app letterboxed; the empty
  `UILaunchScreen` dict of the spike rendered black), device family iPhone +
  iPad. The iOS half of the target lives in `platform/ios/ios.cmake`.
- The game: `CLOVE_IOS_GAME_DIR` (default `platform/ios/demo`) is mirrored
  into `<App>.app/game/` after every build (`platform/ios/bundle_game.sh`).
  A `.cloveignore` in the game (rsync exclude patterns, e.g. `/dist/`) keeps
  junk out.
- No GLEW on iOS. `-DSTATIC_LIB=OFF` (the `love` library is a desktop thing).
- Cache variables: `CLOVE_IOS_GAME_DIR`, `CLOVE_IOS_APP_NAME`,
  `CLOVE_IOS_DISPLAY_NAME`, `CLOVE_IOS_BUNDLE_ID` (default `org.clove.app`),
  `CLOVE_IOS_VERSION`, `CLOVE_IOS_BUILD`, `CLOVE_IOS_ICON`,
  `CLOVE_IOS_LAUNCH_COLOR`, `CLOVE_IOS_TEAM_ID` (see ios-build below).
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
  `graphics_screenFramebuffer()` returns it there, and every "back to the
  screen" (canvas.c too) goes through `graphics_bindScreen()`.
- `gltools.c`: anisotropy is detected with `glGetStringi` instead of GLEW;
  no `GL_TEXTURE_LOD_BIAS`; `glGetTexLevelParameteriv` (ES 3.1) is not
  called -- level 0 is assumed uploaded, which every caller does first.

**The 3D scenes** (`CLOVE_3D`: `love.scene`, `love.model`, GLB models,
Box3D) build for iOS with `platform/ios/build_ios.sh --3d`. Their renderer
(`src/scene3d/render.c`) is GL 3.3 core of the same kind, so it differs on
ES only in its shaders' first line: `#version 300 es` and highp floats and
ints in both stages (a uniform both stages declare, such as `layer`, must
have one precision on ES or the program does not link). Under the Xcode
generator `-Wshorten-64-to-32` is on, and the scene sources build with
`-Werror`, so their size conversions are explicit. `tests/ios_3d/run.sh`
checks it in the simulator (CI: "3D scenes on the simulator"); Artisan
Workshop is the game that needs it. In the simulator's software renderer
the Orbit harbor seen at eye level (tests/golden/scenes/3d_world.fh) loses
some large sky triangles that desktop GL draws at the same size; a scene
seen from above, as the test and Artisan Workshop draw, loses nothing. Not
yet seen on a device.

Why not Metal now: OpenGL ES still ships in the iOS 27.3 SDK, runs on the
GPU on devices, and keeps one renderer for every platform. Rewriting the
renderer for Metal (or SDL_GPU) is a project of its own; ANGLE (GLES over
Metal) is the fallback if Apple removes GLES -- the `CLOVE_ES` code would
not change, only the context creation (risk 1).

### 2.4 Coordinates: pixels everywhere on iOS

On iOS `love.graphics.getWidth()/getHeight()`, the viewport, and every
pointer position are in **pixels** (2622 x 1206), so a script draws and
hit-tests in one space. SDL reports pointers in points; the event pump
scales them (`pointer_scale()` in fh_mainactivity.c).
`love.graphics.getDPIScale()` returns pixels per point (3) so a game can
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
  `love.filesystem.getSaveDirectory()` (SDL_GetPrefPath of config.fh's
  `c.organization` / `c.identity`, default `CLove` / `myGame`)
  -> `<container>/Library/Application Support/<org>/<identity>/`, created on
  demand, trailing `/`. On iOS the engine makes it PhysFS's write directory
  before `main.fh` runs. Check with
  `xcrun simctl get_app_container <udid> <bundle id> data`.
- What the player should be able to take out of the game (a picture of
  their work) goes to `<container>/Documents/`
  (`love.filesystem.getHomeDirectory() .. "/Documents"`), and
  `build_ios.sh --files` shows that folder in the Files app ("On My iPhone"
  -> the app: `UIFileSharingEnabled`, `LSSupportsOpeningDocumentsInPlace`).
  The Files app never shows the save directory.

### 2.6 App lifecycle

SDL3 delivers `SDL_EVENT_WILL_ENTER_BACKGROUND`, `DID_ENTER_BACKGROUND`,
`WILL_ENTER_FOREGROUND`, `DID_ENTER_FOREGROUND`, `TERMINATING`,
`LOW_MEMORY`. A device kills an app that issues GL commands in the
background (the simulator does not), and iOS kills suspended apps without
warning. So (runtime worker):

- background -> stop calling `love_update`/`love_draw`/swap, pause audio,
  call `love_visible(false)`; foreground -> resume, `love_visible(true)`,
  and the first `dt` must not be the whole time spent away.
- `love_focus(false/true)` on resign/become active.
- Done (ios-runtime): SDL3 hands these events only to event watchers, and
  twice each on iOS; `src/platform/lifecycle.c` watches, drops the repeats
  and runs the callbacks. Audio pauses with `alcSuspendContext` (mojoAL's
  mixer stops, every source keeps its sample) and resumes with
  `alcProcessContext`. That sits above `src/audio/device.c` and the limiter
  (`src/audio/output.c`): a suspended context mixes nothing, the limiter's
  stream gets nothing and SDL plays silence, and a device format change
  while away is handled by device.c as at any other time.
- `love_lowmemory()`, and `love_quit()` on `TERMINATING`.
- A game saves on `love_visible(false)`; it may never get another chance.

### 2.7 Touch

SDL synthesizes the mouse from the first finger, so a mouse-driven game
works today (proven). Multitouch becomes callbacks, LOVE-style, which a game
defines only if it wants them -- so a game needs **no new engine symbol** to
use them (an FH script that calls an unknown function fails to load, even
in dead code):

    love_touchpressed(t)    t = [id, x, y, dx, dy, pressure, pen]
    love_touchmoved(t)
    love_touchreleased(t)   t = [id, x, y, dx, dy, pressure, pen, canceled]

A normal lift sets `t[7]` to `false`. A system cancellation or a finger
still down when the app enters the background sets it to `true`. Clear
the capture in both cases and discard the preview on cancellation.

`id` is a small integer, stable while the finger is down; x/y in pixels.
Mouse callbacks gain a 4th element `istouch` (true when SDL synthesized the
event from a finger), so a game that handles touches itself can ignore
those.

### 2.8 Audio

mojoAL on SDL3's CoreAudio backend works unchanged (29/29 game sounds
load). The audio session is *Playback* with *mix with others*: the game is
heard with Silent mode on, and music the player already has playing goes on
underneath at its own volume. `config.fh` can choose another with
`c.audio_category`:

| `c.audio_category` | Device opens as (SDL hint) | Session after | Silent mode | Other audio |
|---|---|---|---|---|
| `"mix"` (default) | Ambient, mix with others (`ambient`) | Playback, mix with others | plays | plays on |
| `"solo"` | SoloAmbient (`AVAudioSessionCategorySoloAmbient`) | Playback | plays | stops |
| `"ambient"` | Ambient, mix with others (`ambient`) | the same | mutes the game | plays on |
| `"soloambient"` | SoloAmbient (`AVAudioSessionCategorySoloAmbient`) | the same | mutes the game | stops |

SDL alone cannot give the first two. It adds *duck others* to every
*Playback* session it sets up (`UpdateAudioSession` in `SDL_coreaudio.m`),
so its default, *Playback, mix with others, duck others*, lowers the
player's music for as long as the session is active, and SDL keeps it
active while the device is open: the whole game. iOS restores the music
only when the session is deactivated. Its `playback` value asks for
*duck others* alone, iOS adds *mix with others* to that, and the session
read back is the same (iOS 26.2 simulator). So for `"mix"` and `"solo"`
the device opens with the category that treats other audio the way the
game wants, Ambient (mixes, ducks nothing) or SoloAmbient (stops it), and
right after it opens CLove makes the active session *Playback* with the
same *mix with others* option or none (`platform_audioOpened()`,
`src/platform/audio_session.m`), which Silent mode does not mute. SDL sets
the session again only when a device opens or closes, so that holds for
the run; SDL stays unpatched.

Any other value is a script error, on desktop too, where a valid one
changes nothing. An `SDL_AUDIO_CATEGORY` environment variable still wins
(`SIMCTL_CHILD_SDL_AUDIO_CATEGORY=...`), and CLove then leaves SDL's
session as it is. The session's category is set when the audio device
opens, so on iOS the engine opens it after `config.fh`
(`open_audio_after_config()` in `fh_mainactivity.c`; desktop keeps its
order), and then prints the session it ended with, read back from
`AVAudioSession`, once:

    CLove audio: iOS session playback, mix with others

`tests/fh/test_audio_session*.fh` require that line (or the one for their
`c.audio_category`) through `run_tests_sim.sh`'s `# ios-console:` check,
with SDL's CoreAudio driver: under `SDL_AUDIO_DRIVER=dummy` SDL sets no
session up and the line says so. What the simulator cannot show, the
iPhone has to: that the game is heard in Silent mode, that the player's
music keeps its volume under `"mix"` and stops under `"solo"`, and that it
is back at full volume after the lock screen or the background.

Before this, `platform_init` set **Ambient**, which Silent mode mutes: on a
phone in Silent mode a game made no sound at all (Stuck in the Box on the
owner's iPhone; `SDL_AUDIO_CATEGORY=playback` brought it back).
Interruptions (a call) are SDL's, background pause/resume is the
lifecycle's (2.6): the lock screen sends the app to the background, which
suspends the mixer as before (the app has no background audio mode). With
no device at all the game runs silent (see "Review fixes" under
Integration).

### 2.9 Frame pacing

`SDL_GL_SwapWindow` does not wait for the display on iOS, so the loop spun
(240 fps in the simulator: battery and heat on a phone). Done (ios-render):
with vsync on, `graphics_swap()` paces to the display's refresh rate on iOS
(60 Hz on an iPhone; no `CADisableMinimumFrameDurationOnPhone`, so no
120 Hz for now).

### 2.10 FH

FH's `os_command()` called `system()`, which the iOS SDK declares
unavailable, so FH did not compile for iOS. Fixed upstream (FH PR #28,
merged at 1df81790): on iOS `os_command()` runs nothing and returns false,
and `os_getOS()` is `"iOS"`. CLove's vendored FH is master's (FH main
deab27c since #63; every re-sync since #48 includes PR #28), and the
spike's force-included `system()` shim (`src/platform/fh_ios_compat.h`) is
gone. FH's networking (ENet) compiles for iOS too.

### 2.11 New engine API (all in `claude/ios-port` or contracted here)

| Binding / callback | State | Meaning |
|---|---|---|
| `love.window.getSafeArea()` -> `[x, y, w, h]` | **done** | area no system UI covers, pixels on iOS; whole window on desktop |
| `love.graphics.getDPIScale()` | **fixed for iOS** | pixels per point (3) |
| `love.system.getOS()` | works | `"iOS"` (SDL_GetPlatform) |
| config.fh `c.audio_category` | **done** | `"mix"` (default), `"solo"`, `"ambient"`, `"soloambient"`: the audio session, section 2.8 |
| `love.filesystem.getSaveDirectory([org, app])` | **done** | writable dir, trailing `/`; no arguments: the game's own (config.fh `c.identity`, `c.organization`) |
| `love_touchpressed/moved/released(t)` | **done** | section 2.7 |
| `love.touch.getTouches()`, `love.touch.getPosition(id)` | **done** | polling, section 2.7 |
| mouse callbacks' `m[3]` = `istouch` | **done** | section 2.7 |
| `love_visible(bool)`, `love_lowmemory()` | **done** | section 2.6 |
| `love.haptics.*` | **done** | section 2.12 |
| `love.motion.*` | **done** | section 2.13 |
| `love.system.share(path[, x, y, w, h])` | **done** | section 2.14 |
| config.fh `c.orientation` | **done** | section 2.15 |
| `love.store.*`, `love_store(e)` | **done** | section 2.16 |
| `love.window.setMode/setFullscreen/setPosition/...` | done | harmless no-ops on iOS |
| `love.event.quit()` | works | ends the app (tests use it); a shipped game must not offer "quit" on iOS (App Review) |

### 2.12 Haptics

`love.haptics` (`src/platform/haptics_ios.m`): single taps are UIKit's
feedback generators, a rubbing texture is one looping 30 s Core Haptics event
whose strength and sharpness are changed as it plays. A generator is made at
its first use, prepared again after each tap and whenever a finger lands. The
engine plays haptics only, so it stays out of the audio session, and is
stopped on the way to the background. If Core Haptics stops it for another
reason, `updateTexture()` answers false and `startTexture()` starts again.

`isSupported()` is Core Haptics' `supportsHaptics`: false on every iPad and in
the Simulator. `CLOVE_IOS_HAPTICS=1` says true, which runs the code there.

iOS gives an app no way to read the *System Haptics* switch. The generators
follow it by themselves; Apple does not document whether Core Haptics does.
**Only an iPhone can say:** what each tap and the texture feel like, whether
they come in time with the picture, and what the switch does to the texture.

### 2.13 Tilt

`love.motion` (`src/platform/motion_ios.m`, the arithmetic in `tilt.c`): Core
Motion's `deviceMotion.gravity` at 60 Hz, turned into the picture's axes by the
interface orientation, minus the resting pose, smoothed over 0.12 s. The sensor
runs only between `start()` and `stop()` and not in the background.

`CMMotionManager` shows no permission prompt and needs no
`NSMotionUsageDescription`: that key belongs to the activity and step APIs
(`CMMotionActivityManager`, `CMPedometer`), which CLove does not link to.

The Simulator has no sensor. **Only an iPhone can say:** that right edge down
is `x` above 0 in both landscapes and upright, and that the smoothing feels
attached. `CLOVE_TILT=x,y` stands in for the sensor everywhere.

### 2.14 Sharing a file

`love.system.share(path[, x, y, w, h])` (`src/platform/share_ios.m`) presents
`UIActivityViewController` over SDL's view controller. The file is looked for
in the save directory, then in Documents. On an iPad the sheet is a popover:
iOS ends an app that gives it no anchor, so without a rectangle it stands in
the middle, without an arrow.

"Save Image" needs `NSPhotoLibraryAddUsageDescription`, and iOS ends an app
that lacks it when the player taps the entry. `build_ios.sh --photos-text`
writes the key (in one language); without it the entry is left out.

### 2.15 Upright games

`c.orientation` in `config.fh` is `"landscape"` (default), `"portrait"` or
`"any"`. iOS wants it in two places: the app's Info.plist, which
`build_ios.sh` fills from the same line of `config.fh` (or `--orientation`),
and SDL's hint, which `platform_init()` sets from the Info.plist before the
window exists, so an upright app starts upright. `config.fh` runs after that
and can only narrow what the Info.plist allows; asking for more prints a line
on the console. When it turns the picture, `love_load` may still see the old
size: the new one comes with `love_resize`, as for any turn. An iPhone has no
upside-down portrait, an iPad has.

`tests/ios_mobile/run.sh` checks an upright app, one that turns, and the share
sheet over both, in the Simulator.

On an iPad with windowed apps on (iPadOS 26.2, iPad Pro 11-inch Simulator)
the app is not full screen in spite of `UIRequiresFullScreen`: the system
shows it scaled in a window, and its window buttons lie over the top left
corner, which `getSafeArea()` does not leave out. Keep that corner free.

### 2.16 Purchases

`love.store` sells non-consumable products (SKILLS.md has the script's side).
`src/platform/store.c` holds the state and the events, `store_ios.swift` asks
Apple, `store_pretend.c` stands in for Apple when `CLOVE_STORE` is set, and
never on a device.

StoreKit 2 because Apple deprecated the Objective-C API; it exists only in
Swift, so this is CLove's one Swift file. Its C side is `store.h`, the target's
bridging header. StoreKit answers on threads of its own: `store.c` keeps
everything behind a lock, and `fh_main_loop()` hands the events to the script
before `love_update`.

- **Ownership** is `Transaction.currentEntitlements`, which Apple verifies and
  keeps on the device. What it last said is also in
  `Library/Application Support/clove-store-owned.json`, so that a player who
  paid is let in with the first frame. Only a transaction with a
  `revocationDate` takes a product away; an empty answer does not. The file is
  not protected: whoever can edit an app's files can unlock the game.
- **`Transaction.updates`** is listened to from the first `load()` on: a
  parent's approval, a purchase on another device, a refund. Call `load()` in
  `love_load` even when no shop is shown.
- A transaction is finished only after the product is written down as owned.
- `restore()` is `AppStore.sync()`, which may ask for the password.

**Tests.** `tests/store/run.sh` runs a small shop against the pretend store,
once for every way a purchase can end. `tests/ios_store/run.sh` runs the same
shop in the Simulator against StoreKit with Apple's local test store
(`StoreKitTest`) built into the app: no account, no network. With a simulated
network error, `Product.products(for:)` there returns an empty list instead of
throwing (iOS 26.2, Xcode 27.3), so the game hears `"noproduct"`, not
`"network"`. Whether an iPhone without a connection does the same is not known.

**Only the App Store can say:** what Apple's window looks like over the game, a
paid purchase, Restore on a second device, a refund by Apple. That needs the
paid developer account, the product in App Store Connect and a TestFlight
build, where purchases are free.

### 2.17 What an upload is checked for

App Store Connect reads the program, not the game, so these belong to the
engine:

- **Privacy manifest.** `platform/ios/PrivacyInfo.xcprivacy` goes to the root
  of every app: no tracking, nothing collected, and Apple's reasons for the two
  kinds of calls the engine makes, file metadata inside the app's container
  (`C617.1`) and the time between events in the app (`35F9.1`). A game that
  does collect something needs its own entries there.
- **No Bluetooth.** SDL's HIDAPI is off on iOS. There it is only a driver for
  Steam Controllers over Bluetooth, behind a hint CLove never set, but it links
  CoreBluetooth, and Apple then wants `NSBluetoothAlwaysUsageDescription`.
  Other gamepads come through Apple's GameController, as before. A
  `CLOVE_TEST_INPUT` build keeps HIDAPI, which SDL's virtual joystick needs.
- **The check.** `build_ios.sh` ends with `platform/ios/check_app.py <App>.app`:
  what the built program imports against the manifest and against the purpose
  texts in Info.plist, and no test store. It fails the build
  (`CLOVE_IOS_CHECK=0` skips it). `tests/ios_app/test_check_app.py` tests its
  rules on any OS.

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
4. **Frame pacing**: done (60 Hz on an iPhone, 2.9); 120 Hz on ProMotion
   phones would need `CADisableMinimumFrameDurationOnPhone`.
5. **MSAA off** on iOS (aliased polygon edges, mostly invisible at 3x).
   `CLOVE_IOS_MSAA=4` turns it on; captures then resolve the window first
   (`graphics_resolveWindow()`).
6. **App exit codes are not observable** through `simctl launch`; tests on
   the simulator read the console (`CLOVE_TEST_OK`, `ERROR:`).
7. **App Store**: no upload has been made yet. The privacy manifest and the
   purpose texts are checked at every build (2.17). Left: no programmatic
   quit, FH's `dlopen` path (unused, but present), dSYMs (Release is built
   without `-g`).
8. **Lua** is not ported to iOS (`lua_mainactivity.c` does not call
   `platform_init`); only the FH backend is.
9. FH's network sessions are served from the main loop, which does not run
   in the background: a session times out while the app is away.
10. Simulator quirk: SDL logs "Unbalanced calls to begin/end appearance
    transitions" at launch; harmless.

---

## 4. Build and run on the simulator

Prerequisites: Xcode (27.3 here) selected with `xcode-select`, CMake >= 3.16,
an iOS simulator runtime. No signing for the simulator.

```sh
# demo, on the one booted simulator, or on --device <UDID>
platform/ios/build_ios.sh --device <UDID>

# a game, with environment for it (passed as SIMCTL_CHILD_*), attached to
# its console
platform/ios/build_ios.sh --game ~/Programming/gamedev/StuckInTheBox \
    --device <UDID> --console STUCK_START=arena STUCK_AUTOPLAY=1 CLOVE_IOS_LOW_DPI=1

# screenshot of whatever is on the simulator
xcrun simctl io <UDID> screenshot out.png

# where the app's writable files are
xcrun simctl get_app_container <UDID> org.clove.app data
```

The first configure takes ~10 seconds (SDL3's configure checks are
preseeded, `platform/ios/sdl_preseed.cmake`); a fresh build ~25 s on an M3
Max. Later builds are incremental and the game is re-copied every time. Build directory default:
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

#### Integration (claude/ios-port)

Done on 2026-12-18 by the integrator. `claude/ios-port` is the spike plus,
in this order: master 81edb3ec (#38 to #49), `claude/ios-build` 7dc38123,
`claude/ios-render` 9ae8880a, `claude/ios-runtime` 62296d20, the
integration commits below, and then master 62998c79 (#48, FH networking),
which landed meanwhile, and later master 7abf282f and 0f1ac85c (#51 to #66,
see "Third master merge" below) and 98214cab (#67, see "Fourth master
merge"). Not yet a PR.

**Conflicts and how they were resolved**

- master into the spike: `graphics_window.c`, `test_window_safearea.fh`,
  SKILLS.md took master's dotted spelling (the safe-area code was the same).
  The merge also left `graphics_getSafeArea()` defined twice in
  graphics.c (both sides added it, in different places); one copy went.
- ios-render: SKILLS.md only (the worker's graphics notes kept).
- ios-runtime, `src/fh_mainactivity.c`: the worker's event pump
  (`handle_event` / `pump_events` / `wait_while_in_background`) kept, with
  master's `CLOVE_FRAME_TRACE` (`PHASE_NS`) and the 3D frame pacing
  threaded through it (`poll_event()` inside the pump, the swap timed in
  `draw_frame()`).
- ios-runtime, `love.filesystem.read()` of a missing file: master (#28) makes
  it a script error naming the file (catchable with `pcall`,
  `test_filesystem.fh`); the worker had made it `null`. Master's contract is
  kept; `test_save_directory.fh` and SKILLS.md now use `exists()` / `pcall`.
- ios-runtime, `src/main.c`: master's CLOVE_3D bundle `chdir` and the
  worker's `exit()` on iOS both kept. `tests/input/events.c`: master's
  audio-format and reload/editor fixtures and the worker's touch, lifecycle
  and terminate ones both kept.

**Added at integration**

- Follow-ups the workers left uncommitted in their worktrees: touch
  coordinates kept in `double` all the way to the script (ios-runtime), and
  `CFBundleSupportedPlatforms` left to Xcode (ios-build, ITMS-90542).
- One API spelling: `tools/migrate_dotted_api.py --apply .` (261 names in 22
  files: the demo, the new tests, the test runner's stub game, docs, C
  comments and error strings). Editor catalogs regenerated with a new
  `touch` area, the touch/visible/lowmemory callbacks, `m[3] = istouch` and
  config.fh's `identity` / `organization`.
- FH: first re-synced to FH main 1df81790 (FH PR #28: no `system()` on
  iOS, `FH_OS` "iOS"), which needed two local touches (the editor support
  PR #28 forgot to regenerate, one `fh.h` comment clang-format reflows). The
  later master merge brought FH main 144e6b1, which has PR #28 and both of
  those already, so the vendored copy is now exactly FH main 144e6b1
  (`diff -rq` empty, microtar headers identical,
  `gen_editor_support.py --check` passes). `src/platform/fh_ios_compat.h`
  and its `-include` are gone.
- `tools/check_native.py` (clang-format + clang-tidy on changed lines) passes
  against master and against the push baseline 4d6b14f, with clang-format
  18.1.8 and with the 18.1.3 the station-07 runner has (the two disagree on
  `{ #name, fn_##name }`; touch.c's `DEF_FN` is fenced off). Long functions are
  split (`handle_event`, `graphics_Texture_setFilter`, the error screen's
  `draw`, `touch_handleEvent`, `filesystem_useSaveDirectory`, the
  lifecycle's `push_transition`, `platform_init`) and magic numbers named.
  The error screen's capture is byte-identical before and after.
- `audio_init()` / `audio_close()` survive a missing device or context (the
  ios-build worker's report): no dangling device, no double close, the
  stream list always exists. (That alone did not make the game run silent:
  a stream still crashed it, found in review; see "Review fixes".)
- `tools/check.sh` runs the touch, lifecycle and terminate fixtures;
  tests/README.md lists the new tests.

**Verified** (on the final tree, after the second master merge, unless
noted)

- Desktop, macOS: `tools/check.sh` and `tools/check.sh --2d` pass with
  nothing skipped (110/110 FH tests, the buttons/touch/lifecycle/terminate
  and audio-format fixtures, FH's sanitized suite, the native checks, the
  3D/Aurelia checks in the first). `tests/check_api.py`: 615 functions
  (before the second merge, which added no CLove binding).
- Stuck in the Box on desktop (`tools/shot.sh`, seed 1): title 120,
  training 300, arena autoplay 600 and 3600, shop 120, game over 120 --
  every PNG byte-identical to master 62998c79's engine (and, before the
  second merge, to 81edb3ec's). A 36000-frame autoplay (seed 7, box 13,
  score 507480) exits 0, also byte-identical.
- iPhone 17 Pro simulator (iOS 26.2), the game bundled (126 files, 9.1 MB:
  main.fh, config.fh, icon.png, src/, assets/): title, the start menu,
  TRAINING, PLAY with the stick, JUMP, FIRE and DASH tapped and held (two
  fingers at once), pause and resume, the options menu, HOME and back
  (same pid, the game paused itself), the FPS meter in
  its corner, every control inside the safe area (186 px insets), a turn
  to the other landscape. A 10-minute `STUCK_AUTOPLAY=1` run at
  `CLOVE_IOS_LOW_DPI=1`: 59-60 fps paced, box 14, no errors, RSS 293 ->
  303 MB. One 4-second launch with real audio: the device opened, no errors.
  (These on the tree before the second master merge; on the final tree:
  the app rebuilt with FH's networking, title, PLAY with the stick and JUMP
  held together, HOME and back on the same pid.) "0% CPU while away", as
  this said, holds only when iOS suspends the app, which the Simulator does
  with SDL's dummy audio driver; with the real audio device open it keeps
  the app running, and the background wait took 10-13% of a core until the
  review fixes (about 1% since; see "Review fixes").
  `platform/ios/run_tests_sim.sh`: **110/110** on the final tree (108/108
  before the merge), none skipped, every test ending by itself, `test_net`
  included.

**Third master merge** (7abf282f, then 0f1ac85c: #51 to #66)

Master brought SDL 3.4.22, the Wayland/EGL GLEW fix, the 2D editor, FH
re-syncs (now FH main deab27c), Orbit, Lua deprecated, Chipmunk/zlib
removed, stb_image 2.34, audio fixes, the shader translator and hidden runs
(`CLOVE_HIDDEN=1`). Conflicts in graphics.c/.h, canvas.c, main.c and
SKILLS.md; fh_mainactivity.c, CMakeLists.txt, error_screen.c, mouse.c,
tests/input/events.c and tools/check.sh merged by themselves.

- The screen: master binds it only through `graphics_bindScreen()`, and
  `graphics_screenFramebuffer()` is the one place that knows which
  framebuffer it is: a hidden run's offscreen one, else the window's own,
  0 on desktop and SDL's UIKit framebuffer on iOS. Reading it with
  `CLOVE_IOS_MSAA` resolves into SDL's resolve framebuffer first
  (`graphics_resolveWindow()`). `graphics_getDefaultFramebuffer()` is gone;
  canvas.c calls `graphics_bindScreen()`. Screenshots are master's
  `graphics_readScreen()` (the screen even while a canvas is bound) with the
  iOS Documents path.
- GL loading: master's `graphics_loadGL()` (`glewContextInit()`) and
  `graphics_setDefaultState()`; on `CLOVE_ES` `graphics_loadGL()` does
  nothing (no GLEW). master's "needs OpenGL 3.3" message says OpenGL ES 3.0
  there.
- Vsync: the iOS pacer reads master's `swapInterval`; `graphics_swap()`
  checks GL errors, presents a hidden window master's way, else paces (iOS)
  and swaps.
- Hidden runs: `graphics_setHidden()` ignores `CLOVE_HIDDEN` on
  `CLOVE_MOBILE` and says so in the log (a phone's window is the screen;
  the Simulator shows nothing unless Simulator.app is open). main.c keeps
  both `hide_if_asked()` and the iOS `finish()`.
- `CLOVE_SHADERXC` defaults OFF on iOS (cmake/shaderxc.cmake): GLES takes the
  game's GLSL as it is and nothing in the app links the translator.
- `platform/ios/sdl_preseed.cmake` regenerated for SDL 3.4.22: three new
  answers (`COMPILER_HAS_SEM_CLOCKWAIT`, `..._NP`,
  `HAVE_PTHREAD_CONDATTR_SETCLOCK`), the rest unchanged; a fresh iOS
  configure runs no check again (10 s).

Verified on the merged tree: `tools/check.sh` and `tools/check.sh --2d` on
macOS, hidden (120/120 FH tests, the hidden-window, input, touch,
lifecycle, terminate, audio and shaderxc checks, the native gate against
4d6b14f and against master); `tests/check_api.py` 615 functions; the 2D
check on Linux in Docker (gcc 14, arm64, Xvfb, EGL and no-GL-3.3 included).
iPhone Air simulator (iOS 26.2), headless: `run_tests_sim.sh` **120/120**,
none skipped; Stuck in the Box bundled (126 files, 9.1 MB): title and
TRAINING at 3x, `STUCK_START=arena STUCK_AUTOPLAY=1` at `CLOVE_IOS_LOW_DPI=1`
(box 2 after 40 s, ~57 fps), `CLOVE_GL_DEBUG=1` with no GL error (window
framebuffer 1), `CLOVE_HIDDEN=1` ignored as above. No crash report.

**Review fixes** (a desktop and an iOS review of the integrated branch)

- **No audio device crashed the game** instead of running silent (pre-existing,
  on master too). Without an OpenAL context `alGetSourcei` writes nothing,
  and `updateStream()` read its uninitialised `state` / `processed`:
  `queued` went below 0, `fillQueue()` wrote `chunks[]` at a negative index
  and decoded past the end of the stream (SIGSEGV in stb_vorbis in the
  Simulator, SIGBUS on macOS). Now `audio_isAvailable()` is false without a
  context, and every source made then is silent (OpenAL name 0): it loads
  -- the file is still opened, so a missing one is still an error and the
  duration is known -- `play()` leaves it stopped, and nothing is queued.
  The engine says it once ("Couldn't open OpenAL default device: the game
  runs without sound."), not per sound. `updateStream()` starts from
  `AL_STOPPED` / 0 and never unqueues more than it queued.
  `tests/audio_none`, run by `tools/check.sh` with
  `SDL_AUDIO_DRIVER=nosuchdriver`.
- **`getSaveDirectory()` with no arguments** ignored config.fh: it said
  `CLove/myGame` while `love.filesystem.write()` wrote to
  `<organization>/<identity>`. It now uses the pair config.fh (or
  `setIdentity()` on iOS) recorded. New `test_save_identity`, the first test
  with a config.fh of its own: both runners copy
  `tests/fh/configs/<test>.fh` next to the test as `config.fh`. It fails on
  the old engine with the `CLove/myGame` path.
- **CPU in the background**: SDL's UIKit backend cannot wait for an event,
  so `SDL_WaitEventTimeout(250)` pumped and slept a millisecond in turn, and
  the Simulator does not suspend an app with a real audio device open:
  10-13% of a core while away. The wait is now `SDL_PollEvent` and
  `SDL_Delay(100)`. Pausing SDL's audio device as well was left out: in
  SDL 3 a paused logical device only mixes silence into a physical device
  that keeps running (`SDL_audio.c`), so it would not let the app be
  suspended either.
- **`CLOVE_GL_DEBUG`** read `GL_FRAMEBUFFER_BINDING` for "window framebuffer"
  after a hidden run had bound its offscreen screen
  (`CLOVE_HIDDEN=offscreen` printed 1); it now prints the window's
  framebuffer and the screen's apart, and the screen's samples.
- **Wide lines on desktop**: a forward-compatible core context, which every
  desktop one is, refuses `glLineWidth` above 1, and that left
  `GL_INVALID_VALUE` on every frame that drew a wide line (156 in 900 frames
  of Stuck in the Box's arena). The width is clamped to what the context
  takes (`geometry.c`); Mesa reports a range of 1..255 and refuses all the
  same, so the context's flags decide. The lines look as they did.
- CHANGELOG entries for the port; this file's stale lines and the headers
  of `build_ios.sh` and `run_tests_sim.sh` brought up to date.

Verified on the review-fix tree:

- macOS, hidden, `SDL_AUDIO_DRIVER=dummy`: `tools/check.sh` and
  `tools/check.sh --2d` pass. That covers 121/121 FH tests (with
  `test_save_identity`), the input, touch, lifecycle, terminate,
  audio-format, audio-free and audio-none fixtures, and the native gate
  against 4d6b14f and against the merged master 0f1ac85c.
  `tests/check_api.py` matches 615 functions. On Linux in Docker (gcc 14,
  arm64, Xvfb, `GITHUB_ACTIONS=true`), `tools/check.sh --2d` passes,
  121/121.
- Lines: a probe with `setLineWidth(3)` had 4 GL errors in 4 frames before
  the fix and none after, on macOS and on Mesa. Stuck in the Box, 900 frames
  of arena autoplay with `CLOVE_GL_DEBUG=1`, had 156 errors before and none
  after. Every capture, on both hidden screens, is byte-identical before and
  after. `test_save_identity` fails on the engine before the fix, with the
  `CLove/myGame` path.
- iPhone Air simulator, headless: `run_tests_sim.sh` passes **121/121**,
  with nothing skipped.
  - Stuck in the Box with `SDL_AUDIO_DRIVER=nosuchdriver STUCK_START=arena
    STUCK_AUTOPLAY=1 CLOVE_IOS_LOW_DPI=1 CLOVE_GL_DEBUG=1`: the "runs
    without sound" line appears once. After 40 s it was at box 2, 60 fps,
    with no GL error and no crash. The same launch crashed in review.
  - With the real device open and `STUCK_MUTE=1`, the app under Settings
    used 1.2-1.8% CPU (10-13% in review). It came back on the same pid,
    paused by the game, and was drawing again.
  - No crash report.

**Fourth master merge** (98214cab: #67, image fixes)

Master's #67 makes mipmapped images draw their colours, with this branch's
`buildMipmaps()` / `minFilterFor()` / `setAnisotropy()` shape, and an
ImageData given to `newImage()` stays usable (`fh_image_t.ownsData`, the
image's c_obj retains the handle). Conflicts in `gltools.c`, `image.c` and
CHANGELOG.md; `src/fhapi/image.c`, `image.h`, `asset.c`,
`graphics_window.c`, SKILLS.md and tests/README.md merged by themselves.

- `gltools.c`: master's code, one copy of each helper, with this branch's
  `CLOVE_ES` parts on top: `hasAnisotropy()` (no GLEW on ES),
  `level0Size()` (ES 3.0 has no `glGetTexLevelParameteriv`, so
  `graphics_Texture_setFilter()` takes the uploaded width and height), and
  no `GL_TEXTURE_LOD_BIAS` on ES. Diffed against master's file, that is all
  that differs, besides the clang-format indentation of the getters and
  the unused `glCheckError()` this branch had removed.
- `image.c`: master's mip chain rebuild for re-rasterized vector art, with
  the `w, h` argument and the `graphics_checkGLError()` calls kept.
- CHANGELOG.md: both sides; #67's mipmap entry is the only one.

Verified on the merged tree: on macOS, hidden, with `SDL_AUDIO_DRIVER=dummy`,
`tools/check.sh` and `tools/check.sh --2d` pass, 123/123 FH tests each
(`test_image_mipmaps` and `test_image_refresh_data` included), with every
fixture, and the native gate passes against 4d6b14f and against master
98214cab. `tests/check_api.py` matches 615 functions. On Linux in Docker
(gcc 14, Xvfb, `GITHUB_ACTIONS=true`), `tools/check.sh --2d` passes,
123/123. iPhone Air simulator, headless: `run_tests_sim.sh` passes
**123/123**, with nothing skipped. Stuck in the Box (126 files, 9.1 MB)
shows its title at 3x. Arena autoplay at `CLOVE_IOS_LOW_DPI=1` with
`CLOVE_GL_DEBUG=1` reached box 2 after 40 s at 54 fps, with no GL error.
No crash report.

**Known gaps**

- No device run, no signing (as before).
- `tools/check_native.py` sees only what the desktop build compiles: code
  under `CLOVE_IOS` / `CLOVE_ES` (the pacer, the ES line path, platform.c's
  iOS half) is formatted but not clang-tidied.
- The app is ended by the OS only (no quit on iOS, by design); "no crash on
  exit" was checked as `simctl terminate` plus no crash report, and by every
  simulator test ending through `love.event.quit()` -> `exit()`.
- `CLOVE_IOS_LOW_DPI=0` still turns low DPI on (ios-runtime's notes).
- At `CLOVE_IOS_LOW_DPI=1` the game's FPS meter overlaps its score (game
  layout; fine at 3x).

#### ios-build
Branch `claude/ios-build` (from `claude/ios-port`). Owns CMakeLists.txt,
platform/ios/**, .github/workflows/ios.yml, .gitignore.

**Done**

- Names: `CLOVE_IOS_APP_NAME` (bundle + executable, letters/digits/`._-`,
  checked) and `CLOVE_IOS_DISPLAY_NAME` (CFBundleDisplayName, spaces fine;
  `build_ios.sh --display-name`).
- App icon: `CLOVE_IOS_ICON` / `--icon`, default `<game>/icon.png`, else
  `platform/ios/icon.png` (CLove's app icon, the heart-ö on pink, 1024x1024
  and opaque; the icon set is in docs/brand/icon/ios).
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
  `CFBundleSupportedPlatforms` is no longer in the template (it listed
  iPhoneSimulator and iPhoneOS in every build, which App Store Connect
  rejects as ITMS-90542); Xcode writes the build's own platform: `[iPhoneOS]`
  in a device build, `[iPhoneSimulator]` in a simulator build.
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
  haptic, sensor and power stay (HIDAPI too at first; off since 2.17).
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
  simulator's first boot ~1.5 min). Green on 7dc38123:
  https://github.com/MuresanVladMihail/CLove/actions/runs/50144630457
  (smoke 2/2, suite 80/80, 24 min).
- Stuck in the Box (a scratch copy, the game folder untouched) built with
  `--name StuckInTheBox --display-name "Stuck in the Box"`: 109 files, 14 MB
  in the app with the .cloveignore below (67 MB folder); home screen shows
  the crisp pixel-art box icon; title and arena autoplay run. Re-checked on
  2026-12-18 with the game's own .cloveignore (now in the game folder) and
  without the .wav music: 124 files, 9.1 MB in the app, nothing from
  dist/, docs/, shots/, tools/ or the desktop saves; arena autoplay with the
  game's touch controls runs, icon on the home screen
  (`ib_shots/v2_home_screen_icon.png`, `ib_shots/v2_stuck_arena.png` under
  `/private/tmp/claude-501/s/365729466569/scratchpad/ios/`).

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
  `exit(exit_status)`), so after `love.event.quit()` or a script error the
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
- ios-runtime, `src/audio/audio.c`, `src/audio/staticsource.c`,
  `src/fhapi/audio.c`: when OpenAL gets no context (seen on the simulator
  while this Mac was in maintenance sleep, where CoreAudio times out twice
  at 15 s and `alcCreateContext` fails with ALC_OUT_OF_MEMORY; on a phone a
  launch during an audio interruption could do the same), the engine starts
  ~30 s late with no sound, which is fine, but:
  (1) `audio_init()` closes the device and returns, leaving
  `moduleData.device` dangling and `audio_StreamInit()` never run
  (`playingStreams` stays NULL); `audio_close()` then destroys a NULL context
  and closes the device a second time. `test_audio_ogg_stream` ended with
  `malloc: *** error for object 0x47: pointer being freed was not allocated`.
  (2) `audio_loadStatic()` returns 0 when `alGenBuffers` fails, so the script
  gets "Could not load sound file assets/tone_stereo.ogg, file does not
  exist" for a file that exists. Suggest: a "no audio" state that
  `audio_close()`, the stream list and newSource respect (silent sources, or
  a clear "audio unavailable" error).
  **Both fixed**: (1) at integration, (2) with silent sources after the
  review (see "Review fixes" under Integration).
- No test failed because of an engine bug when audio works (80/80 here and
  on CI).

**Game worker (game-mobile)**

- Done by the game worker: the `.cloveignore` above (plus `/.gitignore`) is
  in the game folder, and the unused `assets/music_*.wav` are gone (app
  14 MB -> 9.1 MB).
- The home screen squeezes "Stuck in the Box" (it fits, with tight letter
  spacing, on the iPhone Air); a shorter display name would read better.
- `icon.png` at the game's root is what the app icon is made from (scaled
  32x to 1024, on black).

**Left / risks**

- Section 2.1 still describes the empty `UILaunchScreen` dict and section 4
  the ~3.5 min first configure; both are outdated by this branch (not my
  sections: the architect may want to update them when merging).
  **Resolved at integration**: 2.1 describes the storyboard and section 4
  the ~10 s configure.
- The preseed was recorded with Xcode 27.3; CI runs another Xcode. If an
  answer differs there, SDL would use or miss a libc function (a compile
  error at worst). `CLOVE_IOS_SDL_PRESEED=OFF` brings back the real checks.
- App Store items still open: dark/tinted icon variants (optional); dSYMs
  (Release is built without `-g`). The privacy manifest and HIDAPI's
  Bluetooth, open here at first, are settled in 2.17.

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
frame or a return from the background). `love.window.setVsync(false)`:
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
  lines 1 px (macOS: range 1..1, `GL_INVALID_VALUE` for anything wider; the
  engine clamps the width since the review fixes, so no error any more), so
  **the game's rings (`setLineWidth` 2-4) are thicker on iOS than on
  desktop**; giving desktop the triangle path would change desktop pixels,
  so that is the owner's call.
- **Points**: ES sizes `GL_POINTS` only from `gl_PointSize`; the ES vertex
  footer writes 1.0.
- **gltools level 0**: exact now -- `graphics_Texture_setFilter(tex, filter,
  w, h)` takes the uploaded size from the caller on ES (desktop still asks
  GL). Found on the way, on every platform: `glGenerateMipmap` ran while
  `GL_TEXTURE_MAX_LEVEL` was 0, so `love.image.setMipmapFilter()` turned an
  image **black**; fixed (max level first), and vector art rebuilds its
  chain after a re-rasterization.
- **Glyph pages** grow (powers of two from 128) to fit the face's biggest
  glyph: from ~90 px a glyph did not fit a 128 x 128 page and never drew
  (`GL_INVALID_VALUE`) -- 30 pt on a 3x phone. All platforms.
- **Shaders**: GLSL ES 3.00 preamble with highp float/int in both stages, so
  a uniform declared in both links. User shaders work (`test_render_shader`)
  as long as they do not rely on implicit int -> float conversion (ES
  refuses `float x = 1;`); a failed ES compile now prints that hint. Found:
  `love.shader.send(s, name, [4 numbers])` sent every vec4 as a mat2 (GL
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

**4. HiDPI.** `love.window.getDesktopDimension()` is pixels on iOS (2868 x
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
`love.graphics.captureScreenshot` / `love.image.save` path is written to the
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
- The window framebuffer is 0 again (`graphics_screenFramebuffer()`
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
shots: mipmapped images no longer draw black, `love.shader.send` with 4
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
Done, on branch `claude/ios-runtime`. FH upstream PR:
https://github.com/MuresanVladMihail/FH/pull/28, **merged** into FH `main`
(2026-12-17, merge commit 1df81790). CLove's vendored FH is not re-synced yet,
so the `fh_ios_compat.h` shim stays for now (see the last item below).
**Resolved at integration**: FH is re-synced and the shim is gone (2.10).

**Contract (2.6, 2.7, 2.11): implemented as written.** The additions and the
places where behaviour goes beyond the contract are listed under
"Deviations and additions" below. None of them removes or renames anything the
game worker codes against.

What is in the engine:

- **Touch** (`src/touch.c`, `src/include/touch.h`, `src/fhapi/touch.c`):
  `love_touchpressed/moved/released(t)`, `t = [id, x, y, dx, dy, pressure, pen]`.
  `id` is an integer, the lowest free one starting at 1, and stays the same
  while the finger is down. x/y/dx/dy are in the pixels of
  `love.graphics.getWidth/Height` (SDL's 0..1 times the window size, rounded
  to 1/100 px). Release appends the cancellation flag described in section 2.7. Polling:
  `love.touch.getTouches() -> [[id, x, y, pressure, pen], ...]` and
  `love.touch.getPosition(id) -> [x, y] | null`. Mouse callbacks get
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
  for the next frame. While in the background the loop polls the events
  ten times a second (no `love_update`/`love_draw`/swap/GL; it blocked in
  `SDL_WaitEventTimeout` at first, see "Review fixes"). A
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
- **Audio session:** Playback mixed with the player's music, which Silent
  mode does not mute and which leaves that music at its own volume;
  `config.fh`'s `c.audio_category` chooses another before the device opens
  (2.8). SDL's own Playback session would duck the music for the whole
  game, so the device opens as Ambient and CLove makes the session Playback
  afterwards. It was `SDL_HINT_AUDIO_CATEGORY=ambient` here, and Silent mode
  muted every game. An environment variable still wins
  (`SIMCTL_CHILD_SDL_AUDIO_CATEGORY=ambient`). Interruptions (a call, an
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
  `love.filesystem.getSaveDirectory()` with no arguments returns that
  directory. The argument form is unchanged.
- **Quit:** `love.event.quit()` works on iOS and the process now ends (see
  below). `love.system.getOS()` is `"iOS"`.

Deviations and additions (beyond the 2.11 table), all iOS-only or opt-in
unless noted:

1. **`main()` calls `exit(code)` on iOS** (`src/main.c`). SDL3's UIKit
   glue does not exit when `SDL_main` returns (its `exit()` is commented
   out), so after `love.event.quit()` the app stayed alive with no window: a
   black screen for a player, and no end for a test. Now the process ends
   with the game's exit code, so `launchctl list` shows a test finishing.
2. **stdout is line-buffered on iOS** (`setvbuf` in `platform_init`), so
   `simctl launch --stdout=<file>` gets `println` output as it happens
   instead of at exit.
3. **`love.filesystem.read()` of a missing file returns `null`** on every
   platform. Before, it passed a NULL buffer to `fh_new_string()` and
   crashed, which is what any game reading its save on the first run would
   hit. This is a desktop change, but only to a path that used to crash.
   **Superseded at integration:** master (#28) had fixed the same crash the
   other way -- a missing file is a script error naming the file, which
   `pcall` catches, locked in by `test_filesystem.fh` -- and that contract
   is kept. `test_save_directory.fh` now checks `exists()` and a pcall'd
   read.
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
7. `love.touch.getTouches()` / `love.touch.getPosition()` are new bindings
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

- **FH joystick callbacks never fire, on any platform.** (Fixed since, in
  0.8.0: the callbacks fire, the engine keeps every connected pad, and
  tests/fh/test_gamepad.fh checks both with virtual pads; see CHANGELOG.md.)
  `joystick_buttonDown/Up` (src/joystick.c) only call the Lua callbacks.
  `fh_joystick_pressed/released` exist but nothing calls them. On top of
  that, `joystick_added` keeps a single slot and never updates the count,
  so a controller connected after launch (the usual case for Bluetooth on
  iOS) is not counted. Stuck in the Box polls instead and stays
  keyboard-only with more than one pad. Fixing it changes desktop behaviour
  (the game's `love_joystickpressed` would start firing), so it needs its
  own change.
- `love.audio.tell()` reports half the time for a 22050 Hz mono WAV (0.51
  after 1.0 s, with the baseline engine too). It is probably in the mojoAL
  offset backport or the WAV path. Not iOS-specific.
- `CLOVE_IOS_LOW_DPI` is checked for presence, so `=0` also turns it on
  (graphics.c, ios-render).

Changes needed in files this worker does not own (state after the
integration: the error screen has its own lifecycle watch from ios-render
and waits in the background; check.sh runs the three fixture scenarios;
tests/README.md lists the tests; FH is re-synced and the shim is gone;
`platform/ios/run_tests_sim.sh` is the simulator runner, in CI):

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
- FH PR #28 is merged; once CLove re-syncs FH (an FH re-sync PR, as in
  CLAUDE.md), delete `src/platform/fh_ios_compat.h` and its `-include` in
  CMakeLists.txt. The re-synced `c_funcs.c` compiles for iOS by itself, and
  `os_getOS()` then says "iOS".

#### game-mobile
Done in the game's own repository (Stuck in the Box 28c659e: the iOS touch
layer in src/touch, src/platforms, the safe-area layout, the FPS meter, the
.cloveignore). It runs on the integrated engine unchanged; see "Integration".
