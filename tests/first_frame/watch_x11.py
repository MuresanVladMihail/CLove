"""Watches a CLove window on an X server: the first thing it shows is the first frame.

    python3 -B tests/first_frame/watch_x11.py <clove> <game folder>

A desktop window is created hidden and shown with the game's first frame
(graphics_swap() in src/graphics/graphics.c). This starts clove in the folder
(tests/first_frame/main.fh) with CLOVE_HIDDEN=0, once per phase, and every
10 ms until it exits walks the X server's window tree for clove's window
(_NET_WM_PID) and reads its map state, size and a few pixels:

  load   the window exists unmapped for most of love_load, which takes 400
         ms; it is mapped at the size love_load set (1000x700); frame 1's
         colour is in it, in the middle and in the corner the old size did
         not reach, before any later frame's; and nothing but the
         game's frames is seen in it past the moment between the map and the
         first present (GRACE). Frame 1 takes a while to draw, in its
         love_draw and on the GPU (main.fh), so a window shown before it was
         drawn and finished shows something else for longer than that.
  error  love_load fails after 400 ms: the window comes up showing the error
         screen (its pink body and lighter frame). Then this ends the run
         with SIGTERM, which SDL turns into the quit the error screen waits
         for, and clove must exit with 1.

Run it under Xvfb only: the windows it opens are real. tools/check.sh runs it
on Linux in CI and with CLOVE_CHECK_VISIBLE=1. It shares the Xlib setup with
tests/hidden/no_window_x11.py.
"""

import ctypes
import os
from pathlib import Path
import signal
import subprocess
import sys
import time

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "hidden"))
from no_window_x11 import IS_UNMAPPED, LOOK_EVERY, Server, XWindowAttributes  # noqa: E402

IS_VIEWABLE = 2
ALL_PLANES = ctypes.c_ulong(-1).value
Z_PIXMAP = 2
LOAD_MS = 400  # main.fh's LOAD_MS
SIZE = (1000, 700)  # main.fh's setMode, bigger than the 800x600 the window starts at
FIRST = (0, 160, 80)  # main.fh's FIRST
LATER = (200, 120, 0)  # main.fh's LATER
BODY = (227, 60, 119)  # the error screen's body, #E33C77 (error_screen.c)
FRAME = (251, 120, 172)  # and its frame, #FB78AC
UNMAPPED_AT_LEAST = 0.2  # seconds of love_load's 0.4 the window must be seen unmapped
# Seconds from the first look that finds the window mapped to the first
# present, in which the window may show what was under it: the map and the
# swap are two requests (3-4 ms apart measured under Xvfb), and a look comes
# every LOOK_EVERY. Frame 1 was there at the first look in every run measured.
# A window shown before frame 1 was drawn shows something else for the 300 ms
# its love_draw takes and more; before the window waited for its first frame,
# it stood empty for all of love_load.
GRACE = 0.03
GIVE_UP = 30  # seconds
EXIT_WITHIN = 10  # seconds after SIGTERM


def fail(message):
    print("first_frame_x11: " + message, file=sys.stderr)
    sys.exit(1)


class Watcher(Server):
    def __init__(self):
        super().__init__()
        self.x.XGetImage.restype = ctypes.c_void_p
        self.x.XGetImage.argtypes = [ctypes.c_void_p, ctypes.c_ulong, ctypes.c_int, ctypes.c_int,
                                     ctypes.c_uint, ctypes.c_uint, ctypes.c_ulong, ctypes.c_int]
        self.x.XGetPixel.restype = ctypes.c_ulong
        self.x.XGetPixel.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_int]
        self.x.XDestroyImage.argtypes = [ctypes.c_void_p]

    def pixel(self, window, x, y):
        """(r, g, b) at x, y of a viewable window on a TrueColor 24-bit visual, or None."""
        image = self.x.XGetImage(self.display, window, x, y, 1, 1, ALL_PLANES, Z_PIXMAP)
        if not image:
            return None
        value = self.x.XGetPixel(image, 0, 0)
        self.x.XDestroyImage(image)
        return ((value >> 16) & 0xFF, (value >> 8) & 0xFF, value & 0xFF)

    def look(self, pid):
        """(map state, width, height, window) of pid's window, or None while it has none."""
        for window, state in self.windows_of(pid):
            attributes = XWindowAttributes()
            if self.x.XGetWindowAttributes(self.display, window, ctypes.byref(attributes)):
                return state, attributes.width, attributes.height, window
        return None


def start(clove, folder, phase):
    env = dict(os.environ, CLOVE_HIDDEN="0", FIRST_FRAME_PHASE=phase)
    env.pop("CLOVE_NO_ERROR_SCREEN", None)
    env.pop("CLOVE_SCREENSHOT", None)
    env.pop("CLOVE_ERROR_SCREENSHOT", None)
    return subprocess.Popen([clove], cwd=folder, env=env)


def watch_load(watcher, clove, folder):
    run = start(clove, folder, "load")
    began = time.monotonic()
    unmapped_since = mapped_at = None
    mapped_size = None
    pictures = []  # (seconds since mapped, colour) of every look at the mapped window
    while run.poll() is None:
        if time.monotonic() - began > GIVE_UP:
            run.kill()
            fail("load: clove did not finish")
        seen = watcher.look(run.pid)
        now = time.monotonic()
        if seen and seen[0] == IS_UNMAPPED and mapped_at is None and unmapped_since is None:
            unmapped_since = now
        if seen and seen[0] == IS_VIEWABLE:
            if mapped_at is None:
                mapped_at, mapped_size = now, seen[1:3]
            for x, y in ((seen[1] // 2, seen[2] // 2), (seen[1] - 3, seen[2] - 3)):
                colour = watcher.pixel(seen[3], x, y)
                if colour is not None:
                    pictures.append((now - mapped_at, colour))
        time.sleep(LOOK_EVERY)
    if run.returncode != 0:
        fail(f"load: clove exited with {run.returncode}")
    if unmapped_since is None or mapped_at is None:
        fail("load: never saw clove's window unmapped and then mapped")
    if mapped_at - unmapped_since < UNMAPPED_AT_LEAST:
        fail(f"load: the window was mapped {mapped_at - unmapped_since:.3f} s after it was first "
             f"seen, while love_load ({LOAD_MS} ms) ran")
    if tuple(mapped_size) != SIZE:
        fail(f"load: the window came up at {mapped_size[0]}x{mapped_size[1]}, not love_load's "
             f"{SIZE[0]}x{SIZE[1]}")
    colours = [colour for _, colour in pictures]
    if FIRST not in colours:
        fail(f"load: frame 1 was never seen on screen; saw {sorted(set(colours))}")
    if LATER in colours and colours.index(LATER) < colours.index(FIRST):
        fail("load: a later frame was on screen before frame 1")
    strays = [(t, c) for t, c in pictures if c not in (FIRST, LATER) and t > GRACE]
    if strays:
        fail(f"load: the window showed something else than the game's frames: {strays[:5]}")
    print(f"first_frame_x11: load: unmapped for {mapped_at - unmapped_since:.2f} s of love_load, "
          f"mapped at {SIZE[0]}x{SIZE[1]}, frame 1 first; {len(pictures)} looks at the mapped window")


def watch_error(watcher, clove, folder):
    run = start(clove, folder, "error")
    began = time.monotonic()
    unmapped = False
    while run.poll() is None:
        if time.monotonic() - began > GIVE_UP:
            run.kill()
            fail("error: the error screen never came up in a window on screen")
        seen = watcher.look(run.pid)
        unmapped = unmapped or bool(seen and seen[0] == IS_UNMAPPED)
        if seen and seen[0] == IS_VIEWABLE:
            window, height = seen[3], seen[2]
            if (watcher.pixel(window, 18, height // 2) == BODY and
                    watcher.pixel(window, 5, height // 2) == FRAME):
                break
        time.sleep(LOOK_EVERY)
    if run.poll() is not None:
        fail(f"error: clove exited ({run.returncode}) before its error screen was seen")
    if not unmapped:
        fail("error: the window was never seen unmapped, while love_load ran")
    run.send_signal(signal.SIGTERM)
    try:
        code = run.wait(EXIT_WITHIN)
    except subprocess.TimeoutExpired:
        run.kill()
        fail("error: the error screen did not end on SIGTERM")
    if code != 1:
        fail(f"error: clove exited with {code} after a script error, not 1")
    print("first_frame_x11: error: an error in love_load comes up on the error screen, in a window "
          "on screen")


def main(clove, folder):
    watcher = Watcher()
    watch_load(watcher, clove, folder)
    watch_error(watcher, clove, folder)
    print("FIRST_FRAME_X11_OK")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        fail("usage: watch_x11.py <clove> <game folder>")
    main(*sys.argv[1:])
