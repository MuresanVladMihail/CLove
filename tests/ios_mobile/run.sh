#!/bin/bash
# ============================================================================
#  tests/ios_mobile/run.sh -- an upright game, one that turns, and the share
#  sheet, in the iOS Simulator.
#
#    tests/ios_mobile/run.sh --device UDID [--pad] [--build-dir DIR] [--out DIR]
#
#  Builds tests/ios_mobile (main.fh, which checks sizes, safe area, love_resize
#  and love.system.share) twice and launches it:
#    turn      an app that allows any orientation, on a simulator that stands
#              upright; config.fh narrows it to landscape, so the picture turns
#    portrait  an app that allows portrait only
#  and takes the simulator's screenshot of the picture and of the sheet over it
#  in each (<out>/<case>-picture.png, <case>-sheet.png) for a person to look
#  at. The simulator must be an iPhone with a cutout, or with --pad an iPad
#  (where the sheet is a popover), booted already (simctl boot: headless; this
#  never opens Simulator.app), and is left as it was.
#  Exit status: 0 when both cases print CLOVE_TEST_OK and no error.
# ============================================================================
set -uo pipefail

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)

device=""
pad=0
build_dir="$root/build-ios-mobile"
out=""
while [ $# -gt 0 ]; do
	case "$1" in
		--device)    device=$2; shift 2 ;;
		--pad)       pad=1; shift ;;
		--build-dir) build_dir=$2; shift 2 ;;
		--out)       out=$2; shift 2 ;;
		*) echo "run.sh: unknown argument '$1'" >&2; exit 2 ;;
	esac
done
[ -n "$device" ] || { echo "run.sh: pass --device <UDID> of a booted simulator" >&2; exit 2; }
bundle_id=org.clove.mobile
out="${out:-$build_dir/mobile}"
rm -rf "$out"
mkdir -p "$out"
simctl=$(xcrun -f simctl) || exit 2
status=0

# Waits until the console has the marker; fails when the app ends or errs.
wait_for() {
	for _ in $(seq 450); do
		grep -aq "$1" "$log" && return 0
		grep -aq '^ERROR:' "$log" && return 1
		kill -0 "$pid" 2> /dev/null || return 1
		sleep 0.2
	done
	return 1
}

# run_case <name> <app's orientation> <c.orientation> <tall|wide> <turns: 0|1>
run_case() {
	local shot
	"$root/platform/ios/build_ios.sh" --game "$here" --name CLoveMobile --display-name "CLove Mobile" \
		--bundle-id "$bundle_id" --orientation "$2" --build-dir "$build_dir" --device "$device" \
		--no-run || return 1
	log="$out/$1.log"
	# simctl itself, not through xcrun, as platform/ios/run_tests_sim.sh does.
	SIMCTL_CHILD_MOBILE_ORIENTATION=$3 SIMCTL_CHILD_MOBILE_EXPECT=$4 SIMCTL_CHILD_MOBILE_TURNS=$5 \
	SIMCTL_CHILD_MOBILE_PAD=$pad \
	SIMCTL_CHILD_CLOVE_NO_ERROR_SCREEN=1 SIMCTL_CHILD_SDL_AUDIO_DRIVER=dummy \
		"$simctl" launch --console-pty --terminate-running-process "$device" "$bundle_id" \
		> "$log" 2>&1 < /dev/null &
	pid=$!
	for shot in PICTURE SHEET; do
		if wait_for "MOBILE_${shot}_READY"; then
			xcrun simctl io "$device" screenshot \
				"$out/$1-$(echo $shot | tr '[:upper:]' '[:lower:]').png" > /dev/null 2>&1
		fi
	done
	kill "$pid" 2> /dev/null
	xcrun simctl terminate "$device" "$bundle_id" > /dev/null 2>&1
	wait "$pid" 2> /dev/null
	tr -d '\r' < "$log" | grep -aE '^MOBILE |^ERROR:|^CLove(:| share)' | sed "s/^/  $1: /"
	grep -aq CLOVE_TEST_OK "$log" && ! grep -aq '^ERROR:' "$log"
}

run_case turn any landscape wide 1 || { echo "ios_mobile: turn failed"; status=1; }
run_case portrait portrait portrait tall 0 || { echo "ios_mobile: portrait failed"; status=1; }
[ $status = 0 ] && echo "IOS_MOBILE_OK"
exit $status
