#!/bin/bash
# ============================================================================
#  platform/ios/ci_simulator.sh -- print the UDID of an iPhone simulator to
#  test on: an available iPhone on the newest installed iOS runtime. If there
#  is none, one is created ("CLove CI iPhone"). Boots nothing.
#  Used by .github/workflows/ios.yml; on a shared Mac, name your own
#  simulator with --device instead.
# ============================================================================
set -euo pipefail

pick() {
	xcrun simctl list -j devices available | python3 -c '
import json, re, sys
best = None
for runtime, devices in json.load(sys.stdin)["devices"].items():
    m = re.search(r"\.iOS-(\d+)-(\d+)", runtime)
    if not m:
        continue
    version = (int(m.group(1)), int(m.group(2)))
    for d in devices:
        if d["name"].startswith("iPhone") and (best is None or version > best[0]):
            best = (version, d["udid"], d["name"])
if best:
    print(best[1])
    print("ci_simulator.sh: %s, iOS %d.%d" % (best[2], *best[0]), file=sys.stderr)
'
}

udid=$(pick)
if [ -z "$udid" ]; then
	# Newest iOS runtime and the newest iPhone model it supports.
	types=$(mktemp)
	xcrun simctl list -j devicetypes > "$types"
	read -r runtime devtype < <(xcrun simctl list -j runtimes available | python3 -c '
import json, sys
newest = {t["identifier"]: t.get("minRuntimeVersion", 0) for t in json.load(open(sys.argv[1]))["devicetypes"]}
rts = [r for r in json.load(sys.stdin)["runtimes"] if r.get("platform") == "iOS" and r.get("isAvailable", True)]
if not rts:
    sys.exit("ci_simulator.sh: no iOS simulator runtime is installed")
rt = max(rts, key=lambda r: tuple(int(x) for x in r["version"].split(".")))
phones = [d["identifier"] for d in rt.get("supportedDeviceTypes", []) if d.get("productFamily") == "iPhone"]
if not phones:
    sys.exit("ci_simulator.sh: runtime %s supports no iPhone" % rt["identifier"])
print(rt["identifier"], max(phones, key=lambda i: newest.get(i, 0)))
' "$types")
	rm -f "$types"
	echo "ci_simulator.sh: creating 'CLove CI iPhone' ($devtype, $runtime)" >&2
	udid=$(xcrun simctl create "CLove CI iPhone" "$devtype" "$runtime")
fi
echo "$udid"
