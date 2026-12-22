#!/bin/sh
# Use a dedicated test build so the injected input fixture stays out of packages.
# CLOVE_STRICT_PORTABILITY turns the warnings a platform mismatch shows up as
# (an undeclared function, a pointer handed to an int, ...) into errors in
# CLove's own sources; see CMakeLists.txt. CI runs this script on every OS.
set -eu
cd "$(dirname "$0")/.."
# Agents run this on a developer's computer all day, so every clove it starts is
# hidden (CLOVE_HIDDEN=1): no window, no Dock icon, nothing takes the focus.
# CLOVE_HIDDEN=0 runs them in windows, as two CI jobs do; tests/hidden/run.sh
# also checks a hidden frame against a visible one in CI, and here when
# CLOVE_CHECK_VISIBLE=1.
export CLOVE_HIDDEN="${CLOVE_HIDDEN:-1}"
build="${CHECK_BUILD:-build/check}"
mode=ON
case "${1:-}" in
    --2d) mode=OFF ;;
    "") ;;
    *) echo "usage: tools/check.sh [--2d]" >&2; exit 2 ;;
esac
if [ "$mode" = ON ]; then
    sh tools/check_duel.sh
    mkdir -p "$build"
    cc -std=c17 -Isrc/3rdparty/box3d/include tests/aurelia/frustum.c -lm -o "$build/test_frustum"
    "$build/test_frustum"
    cc -std=c17 src/platform/tilt.c tests/motion/test_tilt.c -lm -o "$build/test_tilt"
    "$build/test_tilt"
    python3 -B tests/aurelia/test_gates.py
    python3 -B tools/check_game.py
    python3 -B tests/aurelia/test_art.py
    python3 -B tools/check_art.py
    python3 -B src/3rdparty/FH/tools/gen_editor_support.py --check
    python3 -B src/3rdparty/FH/tools/Sublime/test_fh_builtins.py
    if [ "${GITHUB_ACTIONS:-}" != true ]; then
        # The Actions workflow runs the interpreter in a parallel job.
        mkdir -p "$build/fh-sanitized"
        cp -R src/3rdparty/FH/src src/3rdparty/FH/tests src/3rdparty/FH/Makefile "$build/fh-sanitized/"
        make -C "$build/fh-sanitized" TARGETS=debug_san CC=clang -j "${JOBS:-4}" test-suite
    fi
fi
# The draft graphics backend interface (docs/GRAPHICS_BACKEND.md) is not built
# into the engine yet; this keeps it valid C99. Compile only.
sh tests/gfx_backend/check.sh
cmake -S . -B "$build" -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DCLOVE_3D="$mode" -DUSE_FH=ON -DUSE_LUA=OFF -DSTATIC_LIB=OFF \
  -DBUILD_SHARED_LIBS=OFF -DCMAKE_BUILD_TYPE=Release -DCLOVE_TEST_INPUT=ON \
  -DCLOVE_STRICT_PORTABILITY=ON -DCLOVE_SHADERXC=ON
cmake --build "$build" --target clove -j "${JOBS:-4}"
# The run-time shader translator (src/graphics/shaderxc), which a Metal build
# uses, is built and tested on every OS; on a Mac it also compiles each
# translation with Metal. No window.
cmake --build "$build" --target shaderxc_test -j "${JOBS:-4}"
"$build/shaderxc_test" > "$build/shaderxc.log" || { cat "$build/shaderxc.log"; exit 1; }
grep SHADERXC_TEST_OK "$build/shaderxc.log"
if [ "$mode" = ON ]; then
    python3 -B tests/aurelia/test_native_gates.py "$build"
    python3 -B tools/check_native.py "$build"
fi
bin="$(cd "$build" && pwd)/clove"
# On Linux, what the clove needs to start: libGL.so.1 and the C library, not
# libOpenGL.so.0 or X11's libraries, which many systems lack (CMakeLists.txt,
# OpenGL_GL_PREFERENCE and OS_SPECIFIC_LIBRARIES).
if [ "$(uname -s)" = Linux ]; then sh tests/linux_libs/check.sh "$bin"; fi
export CLOVE_NO_ERROR_SCREEN=1 CLOVE_SCREENSHOT_FRAME=600 CLOVE_SCREENSHOT="$bin-timeout.png"
sh tests/run_tests.sh "$bin"
sh tests/hidden/run.sh "$bin"
# A window on screen appears with the game's first frame. These open real
# windows, so like tests/hidden/run.sh's visible part they run in CI (under
# Xvfb on Linux) and where CLOVE_CHECK_VISIBLE=1 asks for them:
# - on X11, tests/first_frame/watch_x11.py watches the window from outside:
#   the first frame is the first thing in it, and an error in love_load comes
#   up on the error screen;
# - on every OS, test_window_visible once more with CLOVE_HIDDEN=0, where
#   love.window.isVisible() reads SDL's own window flags (the suite above ran
#   it hidden, which answers from the engine's state);
# - on Linux and Windows, tests/first_frame/fullscreen: a full-screen request
#   from config.fh and from love_load. Not on macOS, where it is an animated
#   change of Space that no run here has watched.
visible_run() { # name folder [VAR=value ...]: one run with CLOVE_HIDDEN=0
    name=$1
    folder=$2
    shift 2
    (cd "$folder" && env "$@" CLOVE_HIDDEN=0 SDL_AUDIO_DRIVER=dummy "$bin") > "$build/visible-$name.log" 2>&1 ||
        { cat "$build/visible-$name.log"; exit 1; }
    grep CLOVE_TEST_OK "$build/visible-$name.log"
}
if [ "${CLOVE_CHECK_VISIBLE:-0}" = 1 ] || [ "${GITHUB_ACTIONS:-}" = true ]; then
    if [ "$(uname -s)" = Linux ]; then
        SDL_AUDIO_DRIVER=dummy python3 -B tests/first_frame/watch_x11.py "$bin" tests/first_frame
    fi
    window="$build/visible-window"
    rm -rf "$window" && mkdir -p "$window"
    cp tests/fh/test_window_visible.fh "$window/main.fh"
    cp tests/fh/configs/test_window_visible.fh "$window/config.fh"
    visible_run window "$window"
    if [ "$(uname -s)" != Darwin ]; then
        visible_run fullscreen-config tests/first_frame/fullscreen FULLSCREEN_FROM=config
        visible_run fullscreen-load tests/first_frame/fullscreen FULLSCREEN_FROM=load
    fi
fi
(cd tests/input && CLOVE_TEST_INPUT=buttons "$bin") > "$build/input.log"
grep CLOVE_TEST_OK "$build/input.log"
# Touch and the app lifecycle (iOS), and virtual gamepads plugged in through
# SDL's virtual joystick driver (tests/input/gamepad.c), driven by the same
# fixture. The plain suite above runs these tests with no events; here they
# get them.
for scenario in touch:test_touch_events lifecycle:test_lifecycle_background \
                terminate:test_lifecycle_terminate gamepad:test_gamepad; do
    name=${scenario%%:*}
    dir="$build/input-$name"
    rm -rf "$dir" && mkdir -p "$dir"
    cp "tests/fh/${scenario#*:}.fh" "$dir/main.fh"
    (cd "$dir" && CLOVE_TEST_INPUT="$name" "$bin") > "$dir.log"
    grep CLOVE_TEST_OK "$dir.log"
done
# love.motion with the sensor CLOVE_TILT stands in for.
dir="$build/motion"
rm -rf "$dir" && mkdir -p "$dir"
cp tests/fh/test_motion.fh "$dir/main.fh"
(cd "$dir" && CLOVE_TILT=0.25,-0.5 "$bin") > "$dir.log"
grep CLOVE_TEST_OK "$dir.log"
# One failing callback, among a burst of input, stops the game with its own
# message reported once, and nothing runs after it.
sh tests/callback_error/run.sh "$bin"
(cd tests/audio_device && SDL_AUDIO_DRIVER=dummy CLOVE_TEST_INPUT=audio-format "$bin") > "$build/audio_device.log"
grep CLOVE_TEST_OK "$build/audio_device.log"
# The dummy device mixes without pause here, so sources are freed while the
# mixer is at work; see tests/audio_free/main.fh.
(cd tests/audio_free && SDL_AUDIO_DRIVER=dummy SDL_AUDIO_DUMMY_TIMESCALE=0 "$bin") > "$build/audio_free.log"
grep CLOVE_TEST_OK "$build/audio_free.log"
# No audio device at all: the game runs silent; see tests/audio_none/main.fh.
(cd tests/audio_none && SDL_AUDIO_DRIVER=nosuchdriver "$bin") > "$build/audio_none.log" 2>&1
grep CLOVE_TEST_OK "$build/audio_none.log"
grep "the game runs without sound" "$build/audio_none.log"
# love.video writes files that AVFoundation reads back; see tests/README.md.
if [ "$(uname -s)" = Darwin ]; then sh tests/video/run.sh "$bin" "$build/video"; fi
if [ "$(uname -s)" = Linux ]; then
    # Under Wayland, or X11 with EGL, SDL's GL context is an EGL one with no
    # GLX display behind it; GLEW used to fail there and the game crashed.
    # Draw on EGL and check the pixels. Then ask Mesa for a 3.3 context it
    # cannot make: the run must end with the message, not a crash.
    egl="$build/egl"
    rm -rf "$egl" && mkdir -p "$egl"
    cp tests/fh/test_graphics_2d_render.fh "$egl/main.fh"
    (cd "$egl" && SDL_AUDIO_DRIVER=dummy SDL_VIDEO_FORCE_EGL=1 "$bin") > "$build/egl.log" 2>&1
    grep CLOVE_TEST_OK "$build/egl.log"
    code=0
    (cd "$egl" && SDL_AUDIO_DRIVER=dummy CLOVE_NO_ERROR_SCREEN=1 MESA_GL_VERSION_OVERRIDE=3.2 "$bin") > "$build/no_gl33.log" 2>&1 || code=$?
    [ "$code" -eq 1 ]
    grep "could not start its graphics" "$build/no_gl33.log"
fi
(cd tests/bench_api && "$bin")
if [ "$mode" = ON ]; then tests/run_3d.sh "$bin"; fi
