// Fails if a hidden CLove run (CLOVE_HIDDEN=1) shows anything on the screen.
//
//   no_window <clove> <game folder> [visible]
//
// Starts clove in the folder with CLOVE_HIDDEN=1 and HIDDEN_PHASE=linger
// (tests/hidden/main.fh: it calls everything that could show, move or raise
// its window, then draws frames for a second and a half). Until clove exits,
// every 10 ms it asks the window server which windows are on screen and fails
// if one of them is clove's. It fails too if clove ever becomes a regular app,
// which has a Dock icon and a menu bar, or the active app, which took the focus
// from whoever was working, or if it keeps the display from sleeping, as SDL
// does for a game on screen.
//
// So that a pass means something, it also counts the windows clove has off
// screen: the window exists, hidden, and the check fails if it never saw it.
// With "visible" it checks the check: clove runs shown (CLOVE_HIDDEN=0,
// HIDDEN_PHASE=show) and the window must be seen on screen. That opens a
// window, so run.sh does it only when asked to (CLOVE_CHECK_VISIBLE=1) and in
// CI. clove's own output goes to this program's, for run.sh to read.

import AppKit
import CoreGraphics
import Foundation
import IOKit.pwr_mgt

func fail(_ message: String) -> Never {
    FileHandle.standardError.write(("no_window: " + message + "\n").data(using: .utf8)!)
    exit(1)
}

func windows(of pid: pid_t, _ options: CGWindowListOption) -> Int {
    let info = CGWindowListCopyWindowInfo(options, kCGNullWindowID) as? [[String: Any]] ?? []
    return info.filter { ($0[kCGWindowOwnerPID as String] as? NSNumber)?.int32Value == pid }.count
}

// Whether pid holds a power assertion that keeps the display awake.
func keepsDisplayAwake(_ pid: pid_t) -> Bool {
    var byProcess: Unmanaged<CFDictionary>?
    guard IOPMCopyAssertionsByProcess(&byProcess) == kIOReturnSuccess,
          let all = byProcess?.takeRetainedValue() as NSDictionary?,
          let mine = all[NSNumber(value: pid)] as? [NSDictionary] else {
        return false
    }
    let types: Set<String> = [kIOPMAssertionTypePreventUserIdleDisplaySleep, kIOPMAssertionTypeNoDisplaySleep]
    return mine.contains { types.contains($0[kIOPMAssertionTypeKey] as? String ?? "") }
}

let arguments = CommandLine.arguments
if arguments.count < 3 || arguments.count > 4 || (arguments.count == 4 && arguments[3] != "visible") {
    fail("usage: no_window <clove> <game folder> [visible]")
}
let visible = arguments.count == 4

let clove = Process()
clove.executableURL = URL(fileURLWithPath: arguments[1])
clove.currentDirectoryURL = URL(fileURLWithPath: arguments[2])
var environment = ProcessInfo.processInfo.environment
environment["CLOVE_HIDDEN"] = visible ? "0" : "1"
environment["HIDDEN_PHASE"] = visible ? "show" : "linger"
clove.environment = environment
do {
    try clove.run()
} catch {
    fail("could not start \(arguments[1]): \(error)")
}

let pid = clove.processIdentifier
var looks = 0
var hiddenWindows = 0
var shownWindows = 0
while clove.isRunning && visible {
    shownWindows = max(shownWindows, windows(of: pid, .optionOnScreenOnly))
    RunLoop.current.run(until: Date(timeIntervalSinceNow: 0.01))
}
while clove.isRunning {
    looks += 1
    let problem: String?
    let app = NSRunningApplication(processIdentifier: pid)
    if windows(of: pid, .optionOnScreenOnly) > 0 {
        problem = "a window of clove is on screen"
    } else if app?.activationPolicy == .regular {
        problem = "clove is a regular app, with a Dock icon and a menu bar"
    } else if app?.isActive == true || NSWorkspace.shared.frontmostApplication?.processIdentifier == pid {
        problem = "clove became the active app and took the focus"
    } else if keepsDisplayAwake(pid) {
        problem = "clove keeps the display from sleeping"
    } else {
        problem = nil
    }
    if let problem = problem {
        clove.terminate()
        fail(problem + " (look \(looks))")
    }
    hiddenWindows = max(hiddenWindows, windows(of: pid, .optionAll))
    // Running the loop lets NSRunningApplication see activation changes.
    RunLoop.current.run(until: Date(timeIntervalSinceNow: 0.01))
}
clove.waitUntilExit()

if clove.terminationStatus != 0 {
    fail("clove exited with \(clove.terminationStatus)")
}
if visible {
    if shownWindows == 0 {
        fail("clove ran in a window on screen and the check did not see it")
    }
    print("no_window: saw clove's window on screen when it was meant to be there")
    exit(0)
}
if hiddenWindows == 0 {
    fail("never saw clove's hidden window either, so the check proved nothing")
}
print("no_window: \(looks) looks, clove's window was there (hidden) and never on screen;"
      + " no Dock icon, never active, the display free to sleep")
