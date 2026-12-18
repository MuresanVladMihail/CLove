#!/bin/bash
# ============================================================================
#  tests/ios_3d/run.sh -- the 3D scenes (CLOVE_3D) on OpenGL ES 3.0 in the
#  iOS Simulator.
#
#    tests/ios_3d/run.sh --device UDID [--build-dir DIR] [--out DIR]
#
#  Builds tests/ios_3d with the Orbit harbor (platform/ios/build_ios.sh --3d),
#  launches it at one pixel a point (CLOVE_IOS_LOW_DPI=1: the Simulator's GL
#  ES rasterizes in software) and takes the simulator's screenshot once the
#  scene has drawn for 3 s. The console must have IOS_3D_READY and no ERROR
#  line (love.scene.load fails when GL ES refuses the scene shaders), and the
#  3D pass must cover the red it was drawn over: under 2 % of the screen red
#  (../ios_present/screen_check.swift counts it). The simulator must be
#  booted already (simctl boot: headless; this never opens Simulator.app)
#  and is left as it was.
#  Exit status: 0 when all of that holds.
# ============================================================================
set -uo pipefail

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)

device=""
build_dir="$root/build-ios-3d"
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
bundle_id=org.clove.scene3d
out="${out:-$build_dir/scene3d}"
rm -rf "$out"
mkdir -p "$out" "$build_dir"
stage="$build_dir/game"
rm -rf "$stage"
mkdir -p "$stage"
cp "$here/main.fh" "$stage/"
cp "$root/opt/packages/orbit/examples/3d/harbor.glb" "$stage/"

"$root/platform/ios/build_ios.sh" --3d --game "$stage" --name CLoveScene3D --display-name "CLove 3D" \
	--bundle-id "$bundle_id" --build-dir "$build_dir" --device "$device" --no-run || exit 1

simctl=$(xcrun -f simctl) || exit 2
log="$out/console.log"
# simctl itself, not through xcrun, as platform/ios/run_tests_sim.sh does.
SIMCTL_CHILD_CLOVE_IOS_LOW_DPI=1 SIMCTL_CHILD_SDL_AUDIO_DRIVER=dummy SIMCTL_CHILD_CLOVE_NO_ERROR_SCREEN=1 \
	"$simctl" launch --console-pty --terminate-running-process "$device" "$bundle_id" \
	> "$log" 2>&1 < /dev/null &
pid=$!

# Until the marker, an error, the app's end, or 150 s.
status=0
for _ in $(seq 750); do
	grep -aq -e IOS_3D_READY -e "ERROR" "$log" && break
	kill -0 "$pid" 2> /dev/null || break
	sleep 0.2
done
if grep -aq IOS_3D_READY "$log" && kill -0 "$pid" 2> /dev/null; then
	xcrun simctl io "$device" screenshot "$out/scene.png" > /dev/null 2>&1
fi
kill "$pid" 2> /dev/null
xcrun simctl terminate "$device" "$bundle_id" > /dev/null 2>&1
wait "$pid" 2> /dev/null

if grep -aq "ERROR" "$log" || ! grep -aq IOS_3D_READY "$log"; then
	echo "ios_3d: the scene did not draw (console: $log)"
	tr -d '\r' < "$log" | grep -v 'Unbalanced calls' | tail -20
	status=1
elif [ ! -f "$out/scene.png" ]; then
	echo "ios_3d: no screenshot of the scene"
	status=1
else
	# screen_check exits 1 on green pixels, which the cape has: read its fraction.
	line=$(xcrun swift "$root/tests/ios_present/screen_check.swift" "$out/scene.png" 0)
	echo "$line"
	red=$(printf '%s\n' "$line" | sed -n 's/.*, \([0-9.]*\) red .*/\1/p')
	if [ -z "$red" ] || ! awk -v r="$red" 'BEGIN { exit !(r < 0.02) }'; then
		echo "ios_3d: the 3D pass left ${red:-?} of the screen red"
		status=1
	fi
fi
[ $status = 0 ] && echo "IOS_3D_OK"
exit $status
