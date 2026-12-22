# CLove tests

End-to-end tests that exercise the FH scripting bindings through the real
engine (window, GL context, OpenAL all live), so they cover the layer where
bugs actually hide — the C ↔ script boundary.

## Running

Build CLove first (`./build_osx.sh` or `./build_linux.sh`), then:

```sh
./tests/run_tests.sh            # auto-detects build/clove
./tests/run_tests.sh path/to/clove
```

Exit code is 0 only if every test passes, so it drops straight into CI.

`CLOVE_TEST_SKIP="test_a test_b"` leaves the named tests out (reported as
`SKIP`). It is for a failure that is understood, tracked elsewhere and specific
to one platform; set it next to a comment that says which and why. A name that
matches no test is an error.

Every test runs hidden (`CLOVE_HIDDEN=1`): it has a window and a GL context
as usual, but the window is never shown and nothing takes the focus, so the
suite can run on a computer someone is working at. Nor does it touch their
clipboard: `test_system_and_canvas.fh` writes to the system clipboard only in
CI or with `CLOVE_TEST_CLIPBOARD=1`, and only reads it otherwise. **Agents: run every game hidden on a developer's
computer**, through these scripts or with `CLOVE_HIDDEN=1` yourself. Set
`CLOVE_HIDDEN=0` to watch the windows. `CLOVE_HEADLESS=1` still forces SDL's
dummy video driver, which has no GL, so only the non-GL tests pass with it.

Audio goes to SDL's dummy driver, which mixes without playing, unless
`SDL_AUDIO_DRIVER` names another one.

## Layout

- `fh/test_*.fh` — positive tests. Each is a standalone CLove program whose
  `love_load()` runs assertions (failing via FH's `error()`), prints
  `CLOVE_TEST_OK`, then calls `love.event.quit()`. Pass = exit 0 **and** the
  marker was printed.
- `fh/xfail_*.fh` — negative tests, expected to exit non-zero. These lock in
  the argument-validation guards in the bindings (e.g. `setPixel` with too few
  arguments must error instead of reading past the argument array).

- `fh/assets/` — files the tests load from disk (an `.svg` for the vector art
  test, ...). The runner copies the whole directory next to each test.
- `fh/configs/<test>.fh` — the `config.fh` of a test that needs one; the
  runner (and `platform/ios/run_tests_sim.sh`) copies it next to that test
  as `config.fh`.
- `# ios-console: <line>` — a comment line in a test names a whole line its
  console must have on iOS, besides the marker: `platform/ios/run_tests_sim.sh`
  checks it (the desktop runner does not). The engine's own iOS reports are
  seen that way, such as the audio session it opened with. The audio ones
  (`test_audio_session*`) need SDL's CoreAudio driver: under
  `SIMCTL_CHILD_SDL_AUDIO_DRIVER=dummy` SDL sets no session up, the line
  ends in "(audio driver dummy: SDL did not set it up)" and they fail, so
  leave them out of a run with the dummy driver and run them on their own.

The runner copies each test to a scratch dir as `main.fh` (CLove loads
`main.fh` from the current directory) and runs the engine there.

## What's covered

| Test | Guards |
|------|--------|
| `test_quad` | `newQuad` normalisation + `setViewport`/`getViewport` round-trip (a binding read the wrong argument indices) |
| `test_imagedata` | `newImageData` + `setPixel`/`getPixel` round-trip and pixel independence |
| `test_math_noise` | simplex noise is deterministic, bounded to [-1,1], works in 1..4 D |
| `test_window` | window getters are self-consistent |
| `test_version` | `love.getVersion()` shape |
| `test_image_mipmaps` | a mipmapped image draws its own colours (it drew black: the mip chain was built while `GL_TEXTURE_MAX_LEVEL` was 0), a 1-px checker averages to grey at 0.3 as in LÖVE, and vector art keeps its chain when re-rasterized |
| `test_image_refresh_data` | `refresh(image, data)` with the ImageData the image was made from (a segfault: `newImage` emptied the handle); the image and the handle share pixels and each keeps them alive through a collection; `getIcon()` is null without an icon |
| `test_svg` | vector art: `.svg` loads through `newImage`, reports its authored size, pins/reads its rasterization scale, and re-rasterizes when drawn 8x |
| `test_optional_callbacks` | a game that defines neither `love_load` nor `love_update` still runs its frame instead of erroring out on the missing callback |
| `test_keyboard_isdown` | `love.keyboard.isDown()` answers false for key names the engine doesn't know instead of reading past the end of the key-name table |
| `test_fh_std_namespaces` | FH's `math.`/`string.`/`io.tar.`/`os.`/`json.` spellings are the same functions as the flat names and work next to the `love.*` API |
| `test_fh_gc_frames` | FH keeps collecting while a game allocates every frame: 60 frames of temporaries leave the live heap small (an earlier collector stopped after its first automatic run) |
| `test_audio_ogg_stream` | an Ogg Vorbis file opens as a `"stream"` source (an uninitialised error code rejected every stream), plays, stops and reports its duration |
| `test_audio_stream_replay` | a stream plays from the top after `stop()`, after `stop()` and `play()` in one frame, and after its end; pause and resume keep the place |
| `test_audio_stream_tell_loop` | `tell()` on a looping stream matches what is heard, loop after loop |
| `test_audio_stream_seek` | `seek()` on a stream lands on the sample: 30 ms before the end of a tone it is heard, 30 ms after it is not; out-of-range positions clamp |
| `test_audio_static_seek` | `seek()` and `tell()` on a static source are in seconds of the sound (a seek landed twice as far, `tell()` ran at half speed), and `stop()` and `play()` at once are heard |
| `test_audio_stream_underrun` | a stream that ran dry in a long hitch plays on |
| `test_audio_limiter` | the limiter holds a mix over full scale, leaves one that fits alone, and can be switched off |
| `test_audio_pan` | a centred mono source plays at 0.707 per speaker, a stereo one at 1 |
| `xfail_audio_missing_ogg` | a missing `.ogg` is a script error (stb_vorbis 1.25 reports more than -1) |
| `xfail_audio_limiter_argtype` | `setLimiterEnabled` takes a bool only |
| `test_nav_grid` | love.nav on grids: every search on generated maps (with and without diagonals, costs below and above 1) matches a Dijkstra written in FH and its path is walked back; start == goal, blocked and walled-in goals, slicing, invalidation, cancellation, the shared budget |
| `test_nav_graph` | love.nav on graphs: one-way ramps, disconnected floors, a link cheaper than its length switching the heuristic off, and the Dijkstra oracle on generated graphs |
| `test_nav_gc` | a pending query keeps the map only it references alive through forced collections; a dropped query leaves the shared queue |
| `test_nav_errors`, `test_nav_bad_handles` | every love.nav binding refuses bad handles, cells and nodes off the map, non-finite or fractional numbers, invalid links and budgets below 1 with an error, never a crash |
| `test_editor_nav` | the editor's Navigation tool: strokes, waypoints, the A* preview, solid and sensor tiles, nothing but authored data saved, and the scene package building the same grid |
| `test_render_capture` | `captureScreenshot()` reads back what was drawn, the right way up, at the window's size; on iOS a relative path goes to Documents and loads back by its name |
| `test_render_dimensions` | every size getter agrees (pixels on iOS, where the desktop dimension is the window) |
| `test_render_lines` | `setLineWidth()` is in framebuffer pixels; on OpenGL ES wide lines are triangles with mitred joins |
| `test_render_points` | `points()` draws one pixel per point (ES needs `gl_PointSize`); a mipmapped image drawn small keeps its colour |
| `test_render_shader` | LOVE-style shaders with every kind of `extern` uniform, one uniform in both stages, on GLSL 3.30 and GLSL ES 3.00 |
| `test_haptics` | `love.haptics` with no motor: every call is harmless and answers false, wrong names and arguments are errors. In the Simulator, `SIMCTL_CHILD_CLOVE_IOS_HAPTICS=1` runs the UIKit and Core Haptics code too |
| `test_motion` | `love.motion` with no sensor: harmless, the tilt stays 0; and with `CLOVE_TILT=0.25,-0.5`, which `tools/check.sh` adds. The tilt itself is `tests/motion/test_tilt.c`, plain C |
| `test_share` | `love.system.share` with nothing to share or no share sheet answers false; wrong arguments are errors |
| `test_video` | `love.video`: wrong sizes, options and handles are script errors everywhere; `null` and a reason where there is no encoder; on iOS and macOS a file is written, a second one cancelled, and the music that was playing plays on |
| `test_touch_events` | `love.touch` bindings with no touch screen; with `CLOVE_TEST_INPUT=touch`, finger ids, positions in pixels, cancel, polling and `istouch` on the mouse callbacks |
| `test_gamepad` | `love.joystick` with no pad: `getJoysticks()` agrees with `getCount()`, every binding refuses a missing pad, a number that is no id (-1, 1.5, 2^40, NaN) and bad arguments; with `CLOVE_TEST_INPUT=gamepad`, five virtual pads from SDL's virtual joystick driver (`tests/input/gamepad.c`), two of them there before the engine starts: `love_load` sees those two, `getJoysticks()` lists all five in the order they came (past the four the list starts with), `getGamepadType` ps5/xboxone/switchpro/unknown, `getButtonLabel` cross/a/A-on-east, presses by name from a gamepad and by number from a stick and never twice, `isDown` through the mapping of a pad in DirectInput's button order, rumble strengths reaching the motors, a 10 s rumble still going 0.3 s later, 0 seconds stopping it, a 0.1 s rumble lasting 0.1 s by SDL's clock, `false` from a pad with no motors even to a stop, a gamepad button released once by name, and the first pad in the list and one in the middle unplugged: they leave the list and release their buttons, the others still answer for themselves |
| `test_timer_sleep` | `love.timer.sleep()` refuses no argument, an infinite or NaN count and one past 2^32 - 1 (a cast to `short` made -1 and 40000 about 49 days), sleeps 0 ms for a negative one as LOVE does, and still sleeps |
| `test_lifecycle_background` | lifecycle callbacks change nothing on desktop; with `CLOVE_TEST_INPUT=lifecycle`, background and back are each reported once, nothing runs while away, the first `dt` back is one frame |
| `test_lifecycle_terminate` | with `CLOVE_TEST_INPUT=terminate`, `love_quit` is told once and cannot veto the OS |
| `test_save_directory` | `getSaveDirectory()` with no arguments, a save round trip, and a missing save read as a catchable error |
| `test_audio_session`, `test_audio_session_mix`, `test_audio_session_solo`, `test_audio_session_ambient`, `test_audio_session_soloambient` | on iOS, the audio session the engine ended with, read back from `AVAudioSession`: with no `config.fh` choice, and with `"mix"` named, it is Playback mixed with other audio and not ducking it, which Silent mode does not mute (it was Ambient: no sound at all in Silent mode); `"solo"`, `"ambient"` and `"soloambient"` get theirs. `test_audio_session` also checks that the device plays on after the session changes. On desktop they only run |
| `test_config_orientation` | `c.orientation = "portrait"` changes nothing on desktop, nor in an iOS app whose Info.plist allows landscape only, which says so on the console |
| `xfail_config_orientation` | a `c.orientation` that is not `"landscape"`, `"portrait"` or `"any"` is a script error on every platform |
| `xfail_config_audio_category` | a `c.audio_category` that is not `"mix"`, `"solo"`, `"ambient"` or `"soloambient"` is a script error, on every platform |
| `test_save_identity` | with a `config.fh` naming `c.organization` / `c.identity`, `getSaveDirectory()` with no arguments is that directory, where `love.filesystem.write()` puts the file |
| `test_window_safearea` | `love.window.getSafeArea()` is inside the window, and the whole window on desktop |
| `test_window_visible` | `love.window.isVisible()`: on desktop false in `config.fh` (its own, in `fh/configs/`), in `love_load` after `setMode`, and in the first `love_draw`; true from the next `love_update` on, at `love_load`'s size. A hidden run answers as a window on screen would; with `CLOVE_HIDDEN=0` (which `tools/check.sh` runs too, in CI on every OS) it reads SDL's flags |
| `xfail_setpixel_argcount` | `setPixel` with missing channels must error |
| `xfail_getpixel_argcount` | `getPixel` without coords must error |
| `xfail_setviewport_argcount` | `setViewport` with a missing component must error |
| `xfail_setvectorscale_argcount` | `setVectorScale` without a scale must error |
| `xfail_setkeyrepeat_argcount` | `setKeyRepeat` with no argument must error instead of formatting `args[0]` |

## Adding a test

Copy an existing `fh/test_*.fh`, keep the `check()` helper and the
`love_load()` → `CLOVE_TEST_OK` → `love.event.quit()` shape, and assert
through the `love.*` API. Pure-logic and data bindings (math, image data,
quads, timers, window/version metadata) are the most reliable to assert on;
drawing output isn't checked.

## Desktop and VM regression checks

Run `tools/check.sh` with CMake in PATH. It creates a separate release build,
runs every CLove test, pushes events through SDL in a test-only executable
and times three equivalent FH calls. In `API_NS` the columns are the
namespace (`love.image.getWidth(img)`), the receiver method (`img:getWidth()`)
and a function cached in a local, in ns/iteration. All three must compute the
same result. Timings are descriptive, with no
machine-specific pass threshold. For the standalone interpreter, run
`src/3rdparty/FH/run_tests` for the full ASan + UBSan suite or
`make -C src/3rdparty/FH test-gc` for a quick collector check.

`tests/hidden/run.sh` is run by `tools/check.sh` too. It checks hidden mode
itself: the pixels and sizes of a hidden frame, of a canvas made half-way
through a frame and of a frame after `love.window.setMode()` to a bigger size,
each in the window's own framebuffer and offscreen (`CLOVE_HIDDEN=offscreen`),
and of the error screen; that on macOS and Linux CI the engine draws in the
window's own framebuffer; that a hidden script error ends the run at once with
exit 1 instead of waiting for a key (a watchdog kills a hung run with SIGKILL
and fails it); and, watching from outside a hidden run that calls everything
that could show its window (setMode, setFullscreen, setPosition, ...), that
no window of it is ever on screen: on macOS with `tests/hidden/no_window.swift`,
which also fails on a Dock icon, on becoming the active app and on keeping the
display awake, on Linux with `tests/hidden/no_window_x11.py`, which fails if
one is ever mapped. On macOS a hidden run started from inside a `.app` bundle
must say it gets a Dock icon there. In CI, and with `CLOVE_CHECK_VISIBLE=1`,
it also draws the frame in a window on screen and compares the two: byte for
byte when the hidden one was drawn in the window's own framebuffer on macOS
or Linux, else but for a smoothed edge (`compare_shots()` in
`tests/hidden/main.fh`); `tests/run_3d.sh` compares a 3D frame the same way
(`tests/hidden/compare.py`).

`tests/first_frame/watch_x11.py` is run by `tools/check.sh` on Linux in CI,
and with `CLOVE_CHECK_VISIBLE=1`, under Xvfb only: its windows are real. It
starts `tests/first_frame/main.fh` with `CLOVE_HIDDEN=0` and watches the window
from outside on the X server, every 10 ms: the window must stay unmapped while
`love_load` runs (400 ms), come up at the size `love_load` set and show frame
1 before any later frame, with nothing else in it past the moment between the
map and the first present (30 ms); and an error in `love_load` must come up on
the error screen in a mapped window, which then ends with exit 1 on SIGTERM.
Frame 1 is slow to draw, in its `love_draw` (300 ms) and on the GPU (a shader
made in that `love_draw` loops for each pixel), so a window shown before frame
1 was drawn, or before `glFinish()`, shows black far past those 30 ms: built
with either mistake, the watcher fails.

`tests/first_frame/fullscreen` asks for full screen before the first frame, in
its `config.fh` and, with `FULLSCREEN_FROM=load`, in `love_load`.
`tools/check.sh` runs both with `CLOVE_HIDDEN=0` on Linux and Windows in CI,
and with `CLOVE_CHECK_VISIBLE=1`: `love_load` must see the desktop size; on
Windows the first frame must be drawn at it with the window still off screen,
the window must be full screen after, and leaving full screen must give back
`config.fh`'s size. Elsewhere the window is shown before the first frame (on
Linux under Xvfb no window manager makes it full screen at all). Not on macOS,
where full screen is an animated change of Space that no run here has
watched.

`tests/audio_device` is run by `tools/check.sh` too, because it needs that
test-only executable: `CLOVE_TEST_INPUT=audio-format` changes the format of
SDL's dummy audio device under a playing sound, as unplugging a monitor or
headphones does, and the sound must carry on in time and the program exit
cleanly. So is `tests/audio_free`, with `SDL_AUDIO_DUMMY_TIMESCALE=0`: the
dummy device then mixes without pause, and sources are played and freed while
the mixer is at work, which used to crash. And `tests/audio_none`, with
`SDL_AUDIO_DRIVER=nosuchdriver`: with no audio device the game must run
silent, every source loading and none playing, where a stream used to crash
it.

`tests/video/run.sh` is run by `tools/check.sh` on macOS. `main.fh` there
writes short videos, and `check.m` reads them back with AVFoundation: length,
size, frame count and times, the colours of the first and last frame, which
way up they are, and that a click is heard in the frame it was played in. It
also cancels, quits, fills the disk (a small disk image) and has nowhere to
write, and no partial file may be left; music that was playing must carry on;
with no audio device the track is silent; and SDL's disk driver shows that the
device plays nothing meanwhile. `tests/video/run_metal.sh` does the first part
with frames read back from the Metal backend, which clove does not draw with
yet, and `tests/video/run_ios.sh` in a booted iOS Simulator.

`tests/callback_error/run.sh` is run by `tools/check.sh` as well. Its scripts
fail in every input, window and lifecycle callback and in `love_config`, and
the fixture sends a burst of each kind of input (mouse, keyboard, touch,
gamepads, going to the background): the first callback must be the only one
that runs, and its error must be reported once, as FH made it, with one
traceback. The callbacks used to set the error again from its own rendered
text, which gave `error: main.fh:...: error: boom` with two tracebacks, and
the rest of the frame's input still ran the script.

On Linux, `tools/check.sh` runs `tests/linux_libs/check.sh` right after its
build, and so do `tests/golden/run_golden.sh` and the lua CI job on theirs:
every one of the clove binary's ELF NEEDED entries must be on its list, which
is `libGL.so.1` (every desktop Linux with OpenGL has it, and the clove must
need it), the C library and its parts, zlib and the C++ runtime. GLVND's
`libOpenGL.so.0` (a package of its own that many systems lack), `libGLX.so.0`,
`libGLU.so.1`, `libEGL.so.1` or X11's libraries fail it. It runs nothing.

The A* core is plain C with no engine around it, so it has a test of its own:
`sh tests/nav/run.sh` (`CC=clang` or `CC=gcc-14` to choose) builds
`tests/nav/test_nav.c` with ASan and UBSan and checks every search against a
Dijkstra oracle. CI runs it with both compilers. `tests/nav/bench_nav.c` times
the fixtures in `docs/astar/README.md`.
