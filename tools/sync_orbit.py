#!/usr/bin/env python3
"""Keep opt/packages/orbit identical to the Orbit repository at its pinned commit.

Orbit's home is https://github.com/MuresanVladMihail/Orbit. This folder of
CLove is a copy, so that a plain clone or `git archive` of the engine still
runs Aurelia, the guide and the Orbit tests without a second download.

    python3 -B tools/sync_orbit.py --check            # compare, exit 1 on a difference
    python3 -B tools/sync_orbit.py                    # copy the pinned commit in
    python3 -B tools/sync_orbit.py --from ../Orbit    # use a local clone, no network

To move to a newer Orbit: change "commit" and "tag" in
opt/packages/orbit/SOURCE.json, run this without --check, run tools/check.sh.
"""

import argparse
import filecmp
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
COPY = ROOT / "opt/packages/orbit"
PIN = COPY / "SOURCE.json"
# What belongs to this folder of CLove and has no counterpart in Orbit.
OURS = {"SOURCE.json", "README.md"}
# What belongs to the Orbit repository alone: its front page and its pictures
# of games, its licence file (CLove's own LICENSE.md covers the copy, same
# licence and holder) and its ignore list.
THEIRS = {"README.md", "LICENSE", ".gitignore"}
THEIRS_DIRS = {".git", "docs/games"}


def git(*args, cwd=None):
    done = subprocess.run(("git",) + args, cwd=cwd, text=True, capture_output=True)
    if done.returncode:
        sys.exit("git %s failed: %s" % (" ".join(args), done.stderr.strip()))
    return done.stdout.strip()


def files(base, skip, skip_dirs=()):
    found = set()
    for path in base.rglob("*"):
        rel = path.relative_to(base).as_posix()
        if path.is_file() and rel not in skip and not any(
            rel == d or rel.startswith(d + "/") for d in skip_dirs
        ):
            found.add(rel)
    return found


def checkout(pin, local, into):
    """Put Orbit at the pinned commit into `into`, from a local clone or the network."""
    source = str(Path(local).resolve()) if local else pin["repository"]
    git("init", "-q", str(into))
    git("fetch", "-q", "--depth", "1", source, pin["commit"], cwd=into)
    git("checkout", "-q", "FETCH_HEAD", cwd=into)
    head = git("rev-parse", "HEAD", cwd=into)
    if head != pin["commit"]:
        sys.exit("Orbit is at %s, SOURCE.json pins %s" % (head, pin["commit"]))


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--check", action="store_true", help="compare only")
    parser.add_argument("--from", dest="local", help="a local clone of Orbit")
    args = parser.parse_args()
    pin = json.loads(PIN.read_text())
    for key in ("repository", "tag", "commit"):
        if not isinstance(pin.get(key), str) or not pin[key]:
            sys.exit("%s: \"%s\" must be a non-empty string" % (PIN, key))
    if len(pin["commit"]) != 40:
        sys.exit("%s: \"commit\" must be the full 40-character id" % PIN)

    with tempfile.TemporaryDirectory() as tmp:
        orbit = Path(tmp) / "orbit"
        checkout(pin, args.local, orbit)
        theirs = files(orbit, THEIRS, THEIRS_DIRS)
        ours = files(COPY, OURS)
        if args.check:
            faults = ["missing here: " + f for f in sorted(theirs - ours)]
            faults += ["not in Orbit: " + f for f in sorted(ours - theirs)]
            faults += [
                "differs: " + f
                for f in sorted(theirs & ours)
                if not filecmp.cmp(orbit / f, COPY / f, shallow=False)
            ]
            if faults:
                print("opt/packages/orbit is not Orbit %s (%s):" % (pin["tag"], pin["commit"][:8]))
                print("\n".join("  " + f for f in faults))
                print("Orbit is edited in its own repository; see opt/packages/orbit/README.md.")
                sys.exit(1)
            print("opt/packages/orbit is Orbit %s (%s), %d files" % (pin["tag"], pin["commit"][:8], len(theirs)))
            return
        for f in sorted(ours - theirs):
            (COPY / f).unlink()
        for f in sorted(theirs):
            (COPY / f).parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(orbit / f, COPY / f)
        print("Copied Orbit %s (%s), %d files" % (pin["tag"], pin["commit"][:8], len(theirs)))


if __name__ == "__main__":
    main()
