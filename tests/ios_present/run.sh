#!/bin/bash
# ============================================================================
#  tests/ios_present/run.sh -- what a multisampled iOS screen presents when a
#  frame ends with a scissor on or a canvas bound.
#
#    tests/ios_present/run.sh --device UDID [--build-dir DIR] [--out DIR]
#
#  Builds tests/ios_present as an app (platform/ios/build_ios.sh), launches
#  it in the simulator with CLOVE_IOS_MSAA=4 (at one pixel a point,
#  CLOVE_IOS_LOW_DPI=1: the Simulator's GL ES rasterizes in software), and
#  takes the simulator's screenshot in each phase of main.fh. Each must be
#  red, the whole screen (screen_check.swift). The simulator must be booted
#  already (simctl boot: headless; this never opens Simulator.app) and is
#  left as it was.
#  Exit status: 0 when both screenshots are red.
# ============================================================================
set -uo pipefail

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)

device=""
build_dir="$root/build-ios-present"
out=""
while [ $# -gt 0 ]; do
	case "$1" in
		--device)    device=$2; shift 2 ;;
		--build-dir) build_dir=$2; shift 2 ;;
		--out)       out=$2; shift 2 ;;
		*) echo "run.sh: unknown argument '$1'" >&2; exit 2 ;;
	esac
done
[ -n "$device" ] || { echo "run.sh: pass --device <UDID> of a booted simulator" >&2; exit 2; }
bundle_id=org.clove.present
out="${out:-$build_dir/present}"
rm -rf "$out"
mkdir -p "$out"

"$root/platform/ios/build_ios.sh" --game "$here" --name CLovePresent --display-name "CLove Present" \
	--bundle-id "$bundle_id" --build-dir "$build_dir" --device "$device" --no-run || exit 1

simctl=$(xcrun -f simctl) || exit 2
log="$out/console.log"
# simctl itself, not through xcrun, as platform/ios/run_tests_sim.sh does.
SIMCTL_CHILD_CLOVE_IOS_MSAA=4 SIMCTL_CHILD_CLOVE_IOS_LOW_DPI=1 SIMCTL_CHILD_SDL_AUDIO_DRIVER=dummy \
	"$simctl" launch --console-pty --terminate-running-process "$device" "$bundle_id" \
	> "$log" 2>&1 < /dev/null &
pid=$!

# A screenshot at each phase's marker. One that cannot be trusted to show
# its phase fails, and is never taken again: the scissor one when the
# canvas phase began before it was done, the canvas one when the app had
# ended (it would show the home screen). Done after the canvas screenshot,
# when the app ends, or after 150 s.
status=0
shots=""
alive() { kill -0 "$pid" 2> /dev/null && ! grep -aq PRESENT_END "$log"; }
for _ in $(seq 750); do
	if [ -z "$shots" ] && grep -aq PRESENT_SCISSOR_READY "$log"; then
		xcrun simctl io "$device" screenshot "$out/SCISSOR.png" > /dev/null 2>&1
		shots=SCISSOR
		if grep -aq PRESENT_CANVAS_START "$log"; then
			echo "ios_present: the canvas phase began before the scissor screenshot was taken"
			status=1
		fi
	fi
	if [ "$shots" = SCISSOR ] && grep -aq PRESENT_CANVAS_READY "$log"; then
		xcrun simctl io "$device" screenshot "$out/CANVAS.png" > /dev/null 2>&1
		shots="SCISSOR CANVAS"
		if ! alive; then
			echo "ios_present: the app had ended when the canvas screenshot was taken"
			status=1
		fi
		break
	fi
	alive || break
	sleep 0.2
done
kill "$pid" 2> /dev/null
xcrun simctl terminate "$device" "$bundle_id" > /dev/null 2>&1
wait "$pid" 2> /dev/null

for phase in SCISSOR CANVAS; do
	if [ ! -f "$out/$phase.png" ]; then
		echo "ios_present: no screenshot of the $phase phase (console: $log)"
		status=1
	elif ! xcrun swift "$here/screen_check.swift" "$out/$phase.png"; then
		echo "ios_present: the $phase phase does not show the screen, whole"
		status=1
	fi
done
[ $status = 0 ] && echo "IOS_PRESENT_OK"
exit $status
