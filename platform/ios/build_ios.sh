#!/bin/bash
# ============================================================================
#  platform/ios/build_ios.sh -- build CLove for the iOS Simulator, bundle a
#  game into the app, install it and (optionally) launch it.
#
#    platform/ios/build_ios.sh [options] [VAR=value ...]
#
#  --game DIR        game directory (main.fh ...) to bundle; default the demo
#                    in platform/ios/demo
#  --name NAME       app name (bundle + executable)          default CLove
#  --bundle-id ID    CFBundleIdentifier                      default org.clove.app
#  --build-dir DIR   CMake build directory                   default build-ios-sim
#  --config CFG      Release | Debug                         default Release
#  --device UDID     simulator to install on                 default: the booted
#                    one if exactly one is booted, else required
#  --no-run          build (and install, if a device is known) but don't launch
#  --console         launch attached: the app's stdout/stderr appear here and
#                    the script returns when the app exits (Ctrl-C stops it)
#  VAR=value         environment for the game, passed as SIMCTL_CHILD_VAR
#                    (e.g. STUCK_START=arena STUCK_AUTOPLAY=1 CLOVE_IOS_LOW_DPI=1)
#
#  The first configure (Xcode generator) takes a few minutes; later runs only
#  rebuild what changed. The game is copied into <App>.app/game/ by a
#  post-build step, so editing a .fh file and re-running is enough.
#  Screenshot of the running app:
#      xcrun simctl io <UDID> screenshot out.png
#  See docs/IOS_PORT.md.
# ============================================================================
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)

game="$here/demo"
name="CLove"
bundle_id="org.clove.app"
build_dir="$root/build-ios-sim"
config="Release"
device=""
run=1
console=0
envs=()

while [ $# -gt 0 ]; do
	case "$1" in
		--game)      game=$(cd "$2" && pwd); shift 2 ;;
		--name)      name=$2; shift 2 ;;
		--bundle-id) bundle_id=$2; shift 2 ;;
		--build-dir) build_dir=$2; shift 2 ;;
		--config)    config=$2; shift 2 ;;
		--device)    device=$2; shift 2 ;;
		--no-run)    run=0; shift ;;
		--console)   console=1; shift ;;
		*=*)         envs+=("SIMCTL_CHILD_$1"); shift ;;
		-h|--help)   sed -n '2,30p' "$0"; exit 0 ;;
		*)           echo "build_ios.sh: unknown argument '$1'" >&2; exit 2 ;;
	esac
done

[ -f "$game/main.fh" ] || { echo "build_ios.sh: no main.fh in $game" >&2; exit 2; }

# Configure every time: it is quick once the cache exists, and regenerating
# the Xcode project *before* building matters -- a build that regenerates it
# itself still runs with the old project (e.g. the old game directory).
mkdir -p "$build_dir"
echo "== configure ($build_dir)"
cmake -S "$root" -B "$build_dir" -G Xcode \
	-DCMAKE_SYSTEM_NAME=iOS \
	-DCMAKE_OSX_SYSROOT=iphonesimulator \
	-DCMAKE_OSX_ARCHITECTURES=arm64 \
	-DCMAKE_OSX_DEPLOYMENT_TARGET=16.0 \
	-DSTATIC_LIB=OFF \
	-DCLOVE_IOS_GAME_DIR="$game" \
	-DCLOVE_IOS_APP_NAME="$name" \
	-DCLOVE_IOS_BUNDLE_ID="$bundle_id" > "$build_dir/configure.log" 2>&1 \
	|| { tail -30 "$build_dir/configure.log"; exit 1; }

echo "== build ($config, game: $game)"
if ! cmake --build "$build_dir" --config "$config" --target clove -- -quiet \
		-jobs "$(sysctl -n hw.ncpu)" > "$build_dir/build.log" 2>&1; then
	grep -E "error:|\*\* BUILD FAILED" "$build_dir/build.log" | head -40
	echo "build_ios.sh: build failed, see $build_dir/build.log" >&2
	exit 1
fi
app="$build_dir/$config-iphonesimulator/$name.app"
[ -d "$app" ] || { echo "build_ios.sh: no app at $app" >&2; exit 1; }
echo "   $app"

if [ -z "$device" ]; then
	booted=$(xcrun simctl list devices booted | grep -Eo '\(([0-9A-F-]{36})\)' | tr -d '()' || true)
	if [ "$(printf '%s\n' "$booted" | grep -c .)" = "1" ]; then
		device=$booted
	elif [ $run -eq 1 ]; then
		echo "build_ios.sh: pass --device <UDID> (booted: ${booted:-none})" >&2
		exit 2
	fi
fi
[ -n "$device" ] || exit 0

# Boot only if needed (and say so: whoever boots a simulator shuts it down).
if ! xcrun simctl list devices booted | grep -q "$device"; then
	echo "== booting $device (shut it down with: xcrun simctl shutdown $device)"
	xcrun simctl boot "$device"
	xcrun simctl bootstatus "$device" -b > /dev/null
fi

echo "== install on $device"
xcrun simctl install "$device" "$app"
[ $run -eq 1 ] || exit 0

echo "== launch $bundle_id ${envs[*]:-}"
if [ $console -eq 1 ]; then
	exec env "${envs[@]+"${envs[@]}"}" xcrun simctl launch --console-pty --terminate-running-process "$device" "$bundle_id"
fi
env "${envs[@]+"${envs[@]}"}" xcrun simctl launch --terminate-running-process "$device" "$bundle_id"
