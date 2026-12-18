#!/bin/bash
# Runs the Metal backend's test driver in an iOS Simulator, headless: the
# simulator is booted with simctl, never through Simulator.app, so no
# window appears on the Mac; and never with Metal validation, which crashes
# Apple's compiler service in the Simulator.
#
#   tests/gfx_metal/ios/run.sh --device UDID --app PATH [--out DIR]
#
# One launch, once: a run that crashes is not retried. The driver's output,
# the backend's log and the pictures go to <out> (default: next to the app,
# ios-out/). The simulator is shut down again if this script booted it.
# Exit status: 0 when the run ended with GFX_METAL_TEST_OK.
set -uo pipefail

device=""
app=""
out=""
while [ $# -gt 0 ]; do
    case "$1" in
        --device) device=$2; shift 2 ;;
        --app) app=$2; shift 2 ;;
        --out) out=$2; shift 2 ;;
        *) echo "run.sh: unknown argument '$1'" >&2; exit 2 ;;
    esac
done
[ -n "$device" ] && [ -d "$app" ] || { echo "run.sh: needs --device UDID and --app PATH" >&2; exit 2; }
bundle=org.clove.gfxmetaltest
dest="${out:-$(dirname "$app")/ios-out}"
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
SIMCTL_CHILD_SDL_AUDIO_DRIVER=dummy xcrun simctl launch "$device" "$bundle" > /dev/null || exit 1
data=$(xcrun simctl get_app_container "$device" "$bundle" data)
log="$data/Documents/gfx_metal_test.txt"

# Ends at the driver's last line, at the app's end (a crash among them: ten
# looks in a row, 5 s, that do not find it), or after 300 s.
running() { xcrun simctl spawn "$device" launchctl list 2> /dev/null | grep -q "$bundle"; }
gone=0
for _ in $(seq 600); do
    sleep 0.5
    grep -q "exit status" "$log" 2> /dev/null && break
    if running; then gone=0; else gone=$((gone + 1)); fi
    [ $gone -ge 10 ] && break
done
sleep 1
cp -R "$data/Documents/." "$dest/" 2> /dev/null
xcrun simctl terminate "$device" "$bundle" > /dev/null 2>&1
[ $booted_here = 1 ] && xcrun simctl shutdown "$device"

tail -3 "$dest/gfx_metal_test.txt" 2> /dev/null || echo "(no output: the app ended before it wrote any)"
grep -q "^GFX_METAL_TEST_OK" "$dest/gfx_metal_test.txt" 2> /dev/null
