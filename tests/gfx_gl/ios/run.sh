#!/bin/bash
# Runs the GL backend's test driver (tests/gfx_gl) in an iOS Simulator,
# headless: the simulator is booted with simctl, never through
# Simulator.app, so no window appears on the Mac.
#
#   tests/gfx_gl/ios/run.sh --device UDID --app PATH --mode MODE [--out DIR]
#
# MODE:
#   hidden     the cases on a hidden window (SDL's UIKit framebuffer)
#   offscreen  the cases on the offscreen screen (GFX_TEST_OFFSCREEN=1)
#   shown      the cases on a shown window (GFX_TEST_SHOWN=1): real MSAA
#              framebuffers, real presents
#   probe      the present probe only (main_ios.c): a frame that ends with a
#              depth canvas bound and a scissor on, presented with 4x MSAA;
#              the simulator's screenshot must be red, whole
#
# One launch, once: a run that crashes is not retried. Results go to
# <out>/<mode>/ (default: the app's folder): the driver's output, the
# backend's log, the pictures and, for probe, screen.png. The simulator is
# shut down again if this script booted it. Exit status: 0 when the run
# ended with GFX_GL_TEST_OK (probe: binding kept and status 0).
set -uo pipefail

device=""
app=""
mode=""
out=""
while [ $# -gt 0 ]; do
    case "$1" in
        --device) device=$2; shift 2 ;;
        --app) app=$2; shift 2 ;;
        --mode) mode=$2; shift 2 ;;
        --out) out=$2; shift 2 ;;
        *) echo "run.sh: unknown argument '$1'" >&2; exit 2 ;;
    esac
done
[ -n "$device" ] && [ -d "$app" ] || { echo "run.sh: needs --device UDID and --app PATH" >&2; exit 2; }
case "$mode" in
    hidden) env=() ;;
    offscreen) env=(SIMCTL_CHILD_GFX_TEST_OFFSCREEN=1) ;;
    shown) env=(SIMCTL_CHILD_GFX_TEST_SHOWN=1) ;;
    probe) env=(SIMCTL_CHILD_GFX_GL_PRESENT_PROBE=only) ;;
    *) echo "run.sh: --mode hidden|offscreen|shown|probe" >&2; exit 2 ;;
esac
bundle=org.clove.gfxgltest
dest="${out:-$(dirname "$app")}/$mode"
rm -rf "$dest"
mkdir -p "$dest"

state=$(xcrun simctl list devices | grep "$device" | grep -o '(Booted)\|(Shutdown)')
booted_here=0
if [ "$state" != "(Booted)" ]; then
    xcrun simctl boot "$device" || exit 1
    booted_here=1
fi
xcrun simctl bootstatus "$device" -b > /dev/null
xcrun simctl terminate "$device" "$bundle" > /dev/null 2>&1
xcrun simctl uninstall "$device" "$bundle" > /dev/null 2>&1
xcrun simctl install "$device" "$app" || exit 1
env ${env[@]+"${env[@]}"} SIMCTL_CHILD_SDL_AUDIO_DRIVER=dummy xcrun simctl launch "$device" "$bundle" > /dev/null || exit 1
data=$(xcrun simctl get_app_container "$device" "$bundle" data)
log="$data/Documents/gfx_gl_test.txt"

# Ends at the driver's last line or the probe's, at the app's end (a crash
# among them: ten looks in a row, 5 s, that do not find it, as launchctl's list
# can miss a running app once), or after 300 s.
running() { xcrun simctl spawn "$device" launchctl list 2> /dev/null | grep -q "$bundle"; }
shot=0
gone=0
for _ in $(seq 600); do
    sleep 0.5
    if [ "$mode" = probe ] && [ $shot = 0 ] && grep -q PRESENT_PROBE_SHOWING "$log" 2> /dev/null; then
        sleep 2
        xcrun simctl io "$device" screenshot "$dest/screen.png" > /dev/null 2>&1
        shot=1
    fi
    grep -q "exit status\|present probe status" "$log" 2> /dev/null && break
    if running; then gone=0; else gone=$((gone + 1)); fi
    [ $gone -ge 10 ] && break
done
sleep 1
cp -R "$data/Documents/." "$dest/" 2> /dev/null
xcrun simctl terminate "$device" "$bundle" > /dev/null 2>&1
[ $booted_here = 1 ] && xcrun simctl shutdown "$device"

tail -3 "$dest/gfx_gl_test.txt" 2> /dev/null || echo "(no output: the app ended before it wrote any)"
if [ "$mode" = probe ]; then
    grep -q "present probe status 0" "$dest/gfx_gl_test.txt" 2> /dev/null
else
    grep -q "^GFX_GL_TEST_OK" "$dest/gfx_gl_test.txt" 2> /dev/null
fi
