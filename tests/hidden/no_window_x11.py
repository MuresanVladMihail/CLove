"""Fails if a hidden CLove run (CLOVE_HIDDEN=1) maps a window on an X server.

    python3 -B tests/hidden/no_window_x11.py <clove> <game folder>

The Linux side of no_window.swift. It starts clove in the folder with
CLOVE_HIDDEN=1 and HIDDEN_PHASE=linger (tests/hidden/main.fh: it calls
everything that could show, move or raise its window, then draws frames for a
second and a half). Until clove exits, every 10 ms it walks the X server's
window tree and fails if a window of clove's (_NET_WM_PID) is mapped. So that a
pass means something, it fails too if it never found clove's window at all.
It talks to the server through libX11 with ctypes, so it needs nothing that
xvfb-run does not bring; clove's own output goes to this program's.
"""

import ctypes
import ctypes.util
import os
import subprocess
import sys
import time

IS_UNMAPPED = 0
XA_CARDINAL = 6
SUCCESS = 0
LOOK_EVERY = 0.01  # seconds

Window = ctypes.c_ulong
Atom = ctypes.c_ulong
# A window can go between two requests about it; the error that brings must
# not end this program, as Xlib's default handler would.
ErrorHandler = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.c_void_p, ctypes.c_void_p)


class XWindowAttributes(ctypes.Structure):
    _fields_ = [
        ("x", ctypes.c_int), ("y", ctypes.c_int),
        ("width", ctypes.c_int), ("height", ctypes.c_int),
        ("border_width", ctypes.c_int), ("depth", ctypes.c_int),
        ("visual", ctypes.c_void_p), ("root", Window),
        ("class_", ctypes.c_int), ("bit_gravity", ctypes.c_int),
        ("win_gravity", ctypes.c_int), ("backing_store", ctypes.c_int),
        ("backing_planes", ctypes.c_ulong), ("backing_pixel", ctypes.c_ulong),
        ("save_under", ctypes.c_int), ("colormap", ctypes.c_ulong),
        ("map_installed", ctypes.c_int), ("map_state", ctypes.c_int),
        ("all_event_masks", ctypes.c_long), ("your_event_mask", ctypes.c_long),
        ("do_not_propagate_mask", ctypes.c_long), ("override_redirect", ctypes.c_int),
        ("screen", ctypes.c_void_p),
    ]


def fail(message):
    print("no_window_x11: " + message, file=sys.stderr)
    sys.exit(1)


def xlib():
    lib = ctypes.cdll.LoadLibrary(ctypes.util.find_library("X11") or "libX11.so.6")
    lib.XOpenDisplay.restype = ctypes.c_void_p
    lib.XOpenDisplay.argtypes = [ctypes.c_char_p]
    lib.XDefaultRootWindow.restype = Window
    lib.XDefaultRootWindow.argtypes = [ctypes.c_void_p]
    lib.XInternAtom.restype = Atom
    lib.XInternAtom.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_int]
    lib.XQueryTree.argtypes = [ctypes.c_void_p, Window, ctypes.POINTER(Window), ctypes.POINTER(Window),
                               ctypes.POINTER(ctypes.POINTER(Window)), ctypes.POINTER(ctypes.c_uint)]
    lib.XGetWindowAttributes.argtypes = [ctypes.c_void_p, Window, ctypes.POINTER(XWindowAttributes)]
    lib.XGetWindowProperty.argtypes = [
        ctypes.c_void_p, Window, Atom, ctypes.c_long, ctypes.c_long, ctypes.c_int, Atom,
        ctypes.POINTER(Atom), ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_ulong),
        ctypes.POINTER(ctypes.c_ulong), ctypes.POINTER(ctypes.c_void_p)]
    lib.XFree.argtypes = [ctypes.c_void_p]
    lib.XSetErrorHandler.argtypes = [ErrorHandler]
    lib.XSetErrorHandler.restype = ctypes.c_void_p
    return lib


class Server:
    def __init__(self):
        self.x = xlib()
        self.ignore_errors = ErrorHandler(lambda display, event: 0)
        self.x.XSetErrorHandler(self.ignore_errors)
        self.display = self.x.XOpenDisplay(None)
        if not self.display:
            fail("cannot open the X display " + os.environ.get("DISPLAY", "(DISPLAY unset)"))
        self.root = self.x.XDefaultRootWindow(self.display)
        self.pid_atom = self.x.XInternAtom(self.display, b"_NET_WM_PID", 0)

    def children(self, window):
        root, parent = Window(), Window()
        kids, count = ctypes.POINTER(Window)(), ctypes.c_uint()
        if not self.x.XQueryTree(self.display, window, ctypes.byref(root), ctypes.byref(parent),
                                 ctypes.byref(kids), ctypes.byref(count)):
            return []
        found = [kids[i] for i in range(count.value)]
        if kids:
            self.x.XFree(kids)
        return found

    def pid_of(self, window):
        kind, size = Atom(), ctypes.c_int()
        items, after, data = ctypes.c_ulong(), ctypes.c_ulong(), ctypes.c_void_p()
        status = self.x.XGetWindowProperty(self.display, window, self.pid_atom, 0, 1, 0, XA_CARDINAL,
                                           ctypes.byref(kind), ctypes.byref(size), ctypes.byref(items),
                                           ctypes.byref(after), ctypes.byref(data))
        if status != SUCCESS or not data:
            return None
        pid = ctypes.cast(data, ctypes.POINTER(ctypes.c_long))[0] if items.value else None
        self.x.XFree(data)
        return pid

    def windows_of(self, pid):
        """(window, map_state) for every window of pid, anywhere in the tree."""
        found, pending = [], [self.root]
        while pending:
            window = pending.pop()
            pending.extend(self.children(window))
            if self.pid_of(window) == pid:
                attributes = XWindowAttributes()
                if self.x.XGetWindowAttributes(self.display, window, ctypes.byref(attributes)):
                    found.append((window, attributes.map_state))
        return found


def main(clove, folder):
    server = Server()
    env = dict(os.environ, CLOVE_HIDDEN="1", HIDDEN_PHASE="linger")
    run = subprocess.Popen([clove], cwd=folder, env=env)
    looks = seen = 0
    while run.poll() is None:
        looks += 1
        for window, state in server.windows_of(run.pid):
            seen += 1
            if state != IS_UNMAPPED:
                run.kill()
                fail(f"window 0x{window:x} of clove is mapped (map state {state}, look {looks})")
        time.sleep(LOOK_EVERY)
    if run.returncode != 0:
        fail(f"clove exited with {run.returncode}")
    if not seen:
        fail("never saw clove's hidden window either, so the check proved nothing")
    print(f"no_window_x11: {looks} looks, clove's window was there (unmapped) and never mapped")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        fail("usage: no_window_x11.py <clove> <game folder>")
    main(*sys.argv[1:])
