#!/bin/bash
# ============================================================================
#  platform/ios/run_tests_sim.sh -- run CLove's FH test suite (tests/fh) on an
#  iOS Simulator: the iOS counterpart of tests/run_tests.sh.
#
#    platform/ios/run_tests_sim.sh [options] [test names...]
#
#  --device UDID     simulator to use; default: the booted one if exactly one
#                    is booted. Booted first if it is not (and left booted:
#                    whoever boots it shuts it down)
#  --bundle-id ID    bundle id of the test app            default org.clove.tests
#  --build-dir DIR   CMake build directory                default build-ios-sim
#  --timeout SEC     per test                             default 60
#  --no-build        reuse the app installed by the last run
#  test names        run only these (e.g. test_window xfail_mouse_bad_button)
#
#  One app holds every test: each tests/fh/test_*.fh and xfail_*.fh becomes
#  game/<name>/main.fh, with a copy of tests/fh/assets and opt/packages next
#  to it (and tests/fh/configs/<name>.fh as config.fh, if there is one) as
#  tests/run_tests.sh does, and each launch picks one with
#  CLOVE_IOS_GAME=<name> (CLOVE_NO_ERROR_SCREEN=1 as on desktop).
#
#  The app's exit code cannot be seen through simctl (a script that ends
#  does end the app: main() calls exit() on iOS, where SDL's UIKit backend
#  would keep the process alive), so the console decides, read through a pty:
#    test_*   pass: CLOVE_TEST_OK printed and no "ERROR:" line
#    xfail_*  pass: an "ERROR:" line (the script error under test) and no
#             CLOVE_TEST_OK
#  A test may also name lines its console must have, one per comment line
#  "# ios-console: <the whole line>" in the test file: the engine's own iOS
#  reports, such as the audio session it opened with (test_audio_session*).
#  Those audio tests need SDL's CoreAudio driver, so leave them out of a run
#  with SIMCTL_CHILD_SDL_AUDIO_DRIVER=dummy: there SDL sets no session up.
#  The runner stops a test half a second after its first marker, when the app
#  ends by itself (a crash, so no marker), or at the timeout.
#
#  Tests that cannot run on iOS are listed, with a reason each, in
#  platform/ios/tests_skip.txt. Logs: <build dir>/tests-logs/<name>.log.
#  Exit status: 0 iff every test that ran passed.
# ============================================================================
set -uo pipefail

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)

device=""
bundle_id="org.clove.tests"
build_dir="$root/build-ios-sim"
timeout=60
build=1
only=()

while [ $# -gt 0 ]; do
	case "$1" in
		--device)    device=$2; shift 2 ;;
		--bundle-id) bundle_id=$2; shift 2 ;;
		--build-dir) build_dir=$2; shift 2 ;;
		--timeout)   timeout=$2; shift 2 ;;
		--no-build)  build=0; shift ;;
		-h|--help)   sed -n '3,39p' "$0" | sed 's/^#//'; exit 0 ;;
		-*)          echo "run_tests_sim.sh: unknown option '$1'" >&2; exit 2 ;;
		*)           only+=("${1%.fh}"); shift ;;
	esac
done

if [ -z "$device" ]; then
	booted=$(xcrun simctl list devices booted | grep -Eo '\(([0-9A-F-]{36})\)' | tr -d '()' || true)
	if [ "$(printf '%s\n' "$booted" | grep -c .)" = "1" ]; then
		device=$booted
	else
		echo "run_tests_sim.sh: pass --device <UDID> (booted: ${booted:-none})" >&2
		exit 2
	fi
fi

simctl=$(xcrun -f simctl) || exit 2

mkdir -p "$build_dir"
build_dir=$(cd "$build_dir" && pwd)
stage="$build_dir/tests-stage"
logs="$build_dir/tests-logs"

# ---------------------------------------------------------------------------
# Skip list: "<test name> <reason>" per line, '#' comments.
# ---------------------------------------------------------------------------
skip_reason() {
	[ -f "$here/tests_skip.txt" ] || return 1
	awk -v n="$1" '!/^[[:space:]]*(#|$)/ && $1 == n { $1 = ""; sub(/^ +/, ""); print; found = 1; exit }
	               END { exit !found }' "$here/tests_skip.txt"
}

tests=()
for t in "$root"/tests/fh/test_*.fh "$root"/tests/fh/xfail_*.fh; do
	[ -e "$t" ] || continue
	name=$(basename "$t" .fh)
	if [ ${#only[@]} -gt 0 ]; then
		case " ${only[*]} " in *" $name "*) ;; *) continue ;; esac
	fi
	tests+=("$name")
done
[ ${#tests[@]} -gt 0 ] || { echo "run_tests_sim.sh: no tests matched" >&2; exit 2; }

# ---------------------------------------------------------------------------
# Build: one app, one sub-game per test.
# ---------------------------------------------------------------------------
if [ $build -eq 1 ]; then
	rm -rf "$stage"
	mkdir -p "$stage"
	cat > "$stage/main.fh" <<'EOF'
# CLove test app: every test is a game of its own in game/<name>/, and a
# launch picks one with CLOVE_IOS_GAME=<name> (platform/ios/run_tests_sim.sh).
fn love_load() {
	print("CLove test app: launch with CLOVE_IOS_GAME=<test name>\n");
	return {};
}
fn love_draw(s) {
	love.graphics.print("CLove test app: launch with CLOVE_IOS_GAME=<test name>", 40, 40);
	return 0;
}
fn main() {}
EOF
	for name in "${tests[@]}"; do
		mkdir -p "$stage/$name"
		cp "$root/tests/fh/$name.fh" "$stage/$name/main.fh"
		[ -f "$root/tests/fh/configs/$name.fh" ] && cp "$root/tests/fh/configs/$name.fh" "$stage/$name/config.fh"
		[ -d "$root/tests/fh/assets" ] && cp -R "$root/tests/fh/assets" "$stage/$name/assets"
		[ -d "$root/opt/packages" ] && cp -R "$root/opt/packages" "$stage/$name/packages"
	done
	"$here/build_ios.sh" --game "$stage" --name CLoveTests --display-name "CLove Tests" \
		--bundle-id "$bundle_id" --build-dir "$build_dir" --device "$device" --no-run || exit 1
fi

# ---------------------------------------------------------------------------
# Run
# ---------------------------------------------------------------------------
rm -rf "$logs"
mkdir -p "$logs"

pass=0
fail=0
skipped=0
failed_list=""

# 0 when the log has the marker that ends this kind of test
has_marker() {
	grep -aq 'CLOVE_TEST_OK' "$1" || grep -aq '^ERROR:' "$1"
}

# The app's process, as launchd inside the simulator lists it.
app_running() {
	xcrun simctl spawn "$device" launchctl list 2>/dev/null | grep -q "UIKitApplication:$bundle_id\["
}

# Launches one test and leaves its console in $log; sets $why on a timeout or
# when the app ended by itself without a marker.
launch_once() {
	local name=$1 log=$2 start now pid seen="" i
	why=""
	start=$(date +%s)
	# simctl itself, not through xcrun: killing xcrun would leave simctl
	# running, and its late clean-up (SIGTERM to the app) could hit the next
	# test's launch.
	SIMCTL_CHILD_CLOVE_IOS_GAME="$name" SIMCTL_CHILD_CLOVE_NO_ERROR_SCREEN=1 \
		"$simctl" launch --console-pty --terminate-running-process "$device" "$bundle_id" \
		> "$log" 2>&1 < /dev/null &
	pid=$!

	while kill -0 "$pid" 2>/dev/null; do
		now=$(date +%s)
		if [ -z "$seen" ] && has_marker "$log"; then
			seen=$now
			sleep 0.5          # an error right after the marker still counts
			break
		fi
		if [ $((now - start)) -ge "$timeout" ]; then
			why="timed out after ${timeout}s"
			break
		fi
		sleep 0.2
	done
	if kill -0 "$pid" 2>/dev/null; then
		# simctl passes the SIGTERM on to the app and waits for it to exit.
		# An app whose script already ended dies of it; one still in its game
		# loop (a timeout) takes SIGTERM as a quit event and lives on, so
		# after a moment the simulator is asked to end it instead.
		kill "$pid" 2>/dev/null
		for i in 1 2 3 4 5 6 7 8 9 10; do
			kill -0 "$pid" 2>/dev/null || break
			sleep 0.3
		done
	elif [ -z "$seen" ] && ! has_marker "$log"; then
		why="the app ended without a marker (crash?)"
	fi
	# Make sure it is gone before the next launch: a test app still being
	# torn down can take the next one's launch with it.
	xcrun simctl terminate "$device" "$bundle_id" > /dev/null 2>&1
	for i in 1 2 3 4 5 6 7 8 9 10; do
		app_running || break
		sleep 0.3
	done
	kill -0 "$pid" 2>/dev/null && kill -9 "$pid" 2>/dev/null
	wait "$pid" 2>/dev/null
}

run_one() {
	local name=$1 log="$logs/$1.log" expect_fail=0 note="" t0 secs
	case "$name" in xfail_*) expect_fail=1 ;; esac
	t0=$(date +%s)

	launch_once "$name" "$log"
	# An empty console means the app never got as far as the engine's first
	# line: a launch that went wrong in the simulator, not a test result.
	if [ ! -s "$log" ]; then
		note=" (retried: the first launch printed nothing)"
		launch_once "$name" "$log"
	fi

	secs=$(( $(date +%s) - t0 ))
	local ok_marker=0 err_line=0
	grep -aq 'CLOVE_TEST_OK' "$log" && ok_marker=1
	grep -aq '^ERROR:' "$log" && err_line=1
	local ok=0
	if [ $expect_fail -eq 1 ]; then
		[ $err_line -eq 1 ] && [ $ok_marker -eq 0 ] && ok=1
		[ $ok -eq 1 ] || [ -n "$why" ] || why="expected a script error"
	else
		[ $ok_marker -eq 1 ] && [ $err_line -eq 0 ] && ok=1
		[ $ok -eq 1 ] || [ -n "$why" ] || why="no CLOVE_TEST_OK"
	fi
	# "# ios-console: <line>" in the test: that whole line must be in the
	# console too (the pty ends lines with \r\n).
	local want
	while [ $ok -eq 1 ] && IFS= read -r want; do
		if ! tr -d '\r' < "$log" | grep -aqxF -- "$want"; then
			ok=0
			why="the console has no line \"$want\""
		fi
	done < <(sed -n 's/^# ios-console: //p' "$root/tests/fh/$name.fh")

	if [ $ok -eq 1 ]; then
		pass=$((pass + 1))
		printf '  PASS  %s (%ds)%s\n' "$name" "$secs" "$note"
	else
		fail=$((fail + 1))
		failed_list="$failed_list $name"
		printf '  FAIL  %s (%s, %ds)%s\n' "$name" "$why" "$secs" "$note"
		tr -d '\r' < "$log" | grep -aiE 'error|expected|should|assert' | grep -v 'Unbalanced calls' \
			| head -8 | sed 's/^/        /'
		# and what the console said instead of an "# ios-console:" line
		sed -n 's/^# ios-console: \([^:]*:\).*/\1/p' "$root/tests/fh/$name.fh" | sort -u |
			while IFS= read -r prefix; do
				tr -d '\r' < "$log" | grep -aF -- "$prefix" | head -3 | sed 's/^/        /'
			done
	fi
}

echo "Running CLove FH tests on simulator $device ($bundle_id)"
echo
for name in "${tests[@]}"; do
	if reason=$(skip_reason "$name"); then
		skipped=$((skipped + 1))
		printf '  SKIP  %s (%s)\n' "$name" "$reason"
		continue
	fi
	run_one "$name"
done

echo
echo "------------------------------------"
echo "passed: $pass   failed: $fail   skipped: $skipped"
echo "logs:   $logs"
if [ "$fail" -ne 0 ]; then
	echo "failed:$failed_list"
	exit 1
fi
echo "all tests passed"
