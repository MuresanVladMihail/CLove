#!/bin/sh
# Builds and runs the GL backend's test driver: the cases of tests/gfx_cases
# against clove_gfx_gl, under Xvfb with Mesa llvmpipe.
#
#   tests/gfx_gl/run.sh [gfx_gl_test arguments...]     e.g. --list, or case names
#
# It never opens a GL window on the machine it is started on. Off Linux (or
# with GFX_GL_DOCKER=1) it re-runs itself in Docker, in $GFX_GL_IMAGE (default
# clove-ci-u24:latest), with the worktree mounted at /w; on Linux it starts an
# Xvfb of its own (xvfb-run), so the window is on Xvfb's screen. Audio is the
# dummy driver. Build: $GFX_GL_BUILD (default build/gfx_gl, inside the tree).
# Pictures: <build>/out. Exit status: the driver's (0 when every case that ran
# passed: its last line is GFX_GL_TEST_OK).
set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)

# 1. Off Linux: the same run inside the CI image. The worktree is mounted at
#    a short path: a mount at the same /private/tmp/... path did not appear
#    in the container. --init: xvfb-run waits for a signal that never comes
#    when it is the container's PID 1.
if [ -z "${GFX_GL_IN_DOCKER:-}" ] && { [ "$(uname -s)" != Linux ] || [ "${GFX_GL_DOCKER:-0}" = 1 ]; }; then
    command -v docker > /dev/null || { echo "gfx_gl: needs Docker off Linux; it never runs GL here" >&2; exit 2; }
    exec docker run --rm --init -v "$root:/w" -w /w -e GFX_GL_IN_DOCKER=1 -e GFX_TEST_VERBOSE -e GFX_TEST_OFFSCREEN \
        -e JOBS "${GFX_GL_IMAGE:-clove-ci-u24:latest}" sh /w/tests/gfx_gl/run.sh "$@"
fi
[ "$(uname -s)" = Linux ] || { echo "gfx_gl: Linux only" >&2; exit 2; }

# 2. A display: always an Xvfb of our own, even on a Linux desktop.
if [ -z "${GFX_GL_UNDER_XVFB:-}" ]; then
    command -v xvfb-run > /dev/null || { echo "gfx_gl: needs xvfb-run (package xvfb)" >&2; exit 2; }
    export GFX_GL_UNDER_XVFB=1
    exec xvfb-run -a -s "-screen 0 1280x1024x24" sh "$here/run.sh" "$@"
fi

# 3. Build the driver (EXCLUDE_FROM_ALL: only this target) and run it.
build="${GFX_GL_BUILD:-$root/build/gfx_gl}"
jobs="${JOBS:-$(nproc 2> /dev/null || echo 4)}"
mkdir -p "$build"
[ -f "$build/CMakeCache.txt" ] ||
    cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=Release -DSTATIC_LIB=OFF > "$build/configure.log" 2>&1 ||
    { tail -30 "$build/configure.log"; exit 2; }
cmake --build "$build" --target gfx_gl_test -j "$jobs"
out="$build/out"
mkdir -p "$out"
# Twice: the window's own framebuffer (what Xvfb gives a hidden run), then
# the backend's offscreen framebuffer (CLOVE_HIDDEN=offscreen), unless GFX_TEST_OFFSCREEN
# picks one of them.
status=0
for mode in ${GFX_TEST_OFFSCREEN:-0 1}; do
    name=window
    [ "$mode" = 1 ] && name=offscreen
    mkdir -p "$out/$name"
    echo "== gfx_gl_test, $name screen"
    SDL_AUDIO_DRIVER=dummy SDL_VIDEO_DRIVER=x11 LIBGL_ALWAYS_SOFTWARE=1 GALLIUM_DRIVER=llvmpipe \
        GFX_TEST_OFFSCREEN=$mode "$build/gfx_gl_test" --out "$out/$name" "$@" || status=1
done
exit $status
