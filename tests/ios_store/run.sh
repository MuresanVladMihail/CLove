#!/bin/bash
# ============================================================================
#  tests/ios_store/run.sh -- love.store against StoreKit itself, in the iOS
#  Simulator, with Apple's local test store (StoreKitTest) behind it: no
#  account, no network, nothing is paid.
#
#    tests/ios_store/run.sh --device UDID [--build-dir DIR] [--no-build] [mode ...]
#
#  Builds tests/store/main.fh into an app with tests/ios_store/session.swift
#  and launches it once for each mode, from a clean install; "again" launches
#  over "ok" and wants the purchase remembered. The simulator must be booted
#  already (simctl boot: headless) and is left as it was.
#  Logs: <build dir>/store-logs. Exit status: 0 when every mode passed.
#
#  Not covered, because only the real App Store has it: Apple's purchase
#  window, the password, a real refund, a second device.
# ============================================================================
set -uo pipefail
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
device=""
build_dir="$root/build-ios-store"
build=1
modes=()
while [ $# -gt 0 ]; do
	case "$1" in
		--device)    device=$2; shift 2 ;;
		--build-dir) build_dir=$2; shift 2 ;;
		--no-build)  build=0; shift ;;
		-*)          echo "run.sh: unknown option '$1'" >&2; exit 2 ;;
		*)           modes+=("$1"); shift ;;
	esac
done
[ -n "$device" ] || { echo "run.sh: pass --device <UDID> of a booted simulator" >&2; exit 2; }
[ ${#modes[@]} -gt 0 ] || modes=(ok again owned cancel pending refund fail offline)
bundle_id=org.clove.store
app="$build_dir/Release-iphonesimulator/CLoveStore.app"
logs="$build_dir/store-logs"
simctl=$(xcrun -f simctl) || exit 2
if [ $build = 1 ]; then
	game="$build_dir/store-game"
	mkdir -p "$game"
	cp "$root/tests/store/main.fh" "$here/Unlock.storekit" "$game/"
	# The test store must never be uploaded, which is what check_app.py says.
	CLOVE_IOS_CHECK=0 "$root/platform/ios/build_ios.sh" --game "$game" --name CLoveStore --bundle-id "$bundle_id" \
		--build-dir "$build_dir" --cmake -DCLOVE_IOS_STORE_TEST=ON --no-run || exit 1
fi
mkdir -p "$logs"
platform=$(xcrun --sdk iphonesimulator --show-sdk-platform-path)
status=0
for mode in "${modes[@]}"; do
	[ "$mode" = again ] || "$simctl" uninstall "$device" "$bundle_id" > /dev/null 2>&1
	[ "$mode" = again ] || "$simctl" install "$device" "$app" || exit 1
	log="$logs/$mode.log"
	SIMCTL_CHILD_CLOVE_STORE_SESSION=$mode SIMCTL_CHILD_CLOVE_NO_ERROR_SCREEN=1 \
	SIMCTL_CHILD_SDL_AUDIO_DRIVER=dummy SIMCTL_CHILD_CLOVE_IOS_LOW_DPI=1 \
	SIMCTL_CHILD_DYLD_FRAMEWORK_PATH="$platform/Developer/Library/Frameworks" \
	SIMCTL_CHILD_DYLD_LIBRARY_PATH="$platform/Developer/usr/lib" \
		perl -e 'alarm 90; exec @ARGV' "$simctl" launch --console-pty \
		--terminate-running-process "$device" "$bundle_id" > "$log" 2>&1 < /dev/null
	"$simctl" terminate "$device" "$bundle_id" > /dev/null 2>&1
	if grep -aq CLOVE_TEST_OK "$log" && ! grep -aq '^ERROR:' "$log"; then
		echo "  PASS  $mode"
	else
		echo "  FAIL  $mode ($log)"
		tr -d '\r' < "$log" | grep -aE '^(ERROR|SESSION|STORE|CLove store|dyld)' | sed 's/^/        /'
		status=1
	fi
done
"$simctl" uninstall "$device" "$bundle_id" > /dev/null 2>&1
[ $status = 0 ] && echo IOS_STORE_OK
exit $status
