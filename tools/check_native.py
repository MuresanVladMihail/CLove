"""Check the lines changed since Station 07's last pre-migration build."""

import json
import os
from pathlib import Path
import re
import subprocess
import sys

BASE = os.environ.get("CLOVE_CHECK_BASE", "19bc98b3df51f2fc5019ce903418773b54f17e75")
ROOTS = ("src", "native", "tests")
HUNK = re.compile(r"^@@ [^ ]+ \+(\d+)(?:,(\d+))? @@", re.MULTILINE)


def git(*args):
    return subprocess.check_output(["git", *args], text=True)


def owned(path):
    if path.suffix not in (".c", ".h", ".cpp", ".hpp"):
        return False
    if "3rdparty" in path.parts:
        # FH's own interpreter is maintained here. Exclude its nested vendors.
        return path.parent == Path("src/3rdparty/FH/src") and path.stem != "cJSON"
    return not path.name.startswith("stb_")


def changed_lines():
    # git diff against a commit includes staged and unstaged edits. Untracked
    # files need an explicit pass so new modules get checked before git add.
    if subprocess.run(["git", "cat-file", "-e", BASE]).returncode:
        raise SystemExit(
            f"Missing native check baseline. Fetch commit {BASE} or set CLOVE_CHECK_BASE to the last reviewed commit."
        )
    dirty = git("diff", "--name-only", "-z", "--no-renames", BASE, "--", *ROOTS)
    added = git("ls-files", "-z", "--others", "--exclude-standard", "--", *ROOTS)
    new_files = set(added.split("\0"))
    for name in sorted(set(dirty.split("\0")) | new_files):
        path = Path(name)
        if not owned(path) or not path.is_file():
            continue
        if name in new_files:
            yield name, [[1, max(1, len(path.read_bytes().splitlines()))]]
            continue
        diff = git("diff", "--no-ext-diff", "-U0", BASE, "--", name)
        spans = [[int(a), int(a) + int(n or 1) - 1] for a, n in HUNK.findall(diff) if n != "0"]
        if spans:
            yield name, spans


def run(*command):
    subprocess.run(command, check=True, text=True, capture_output=True)


def check(build, changes):
    if not (build / "compile_commands.json").is_file():
        raise SystemExit("Configure CMake with -DCMAKE_EXPORT_COMPILE_COMMANDS=ON first")
    files = []
    for name, spans in changes:
        ranges = [f"--lines={first}:{last}" for first, last in spans]
        run("clang-format", "--dry-run", "--Werror", *ranges, name)
        files.append({"name": name, "lines": spans})
    if files:
        paths = [entry["name"] for entry in files]
        run("clang-tidy", "-p", build, "--quiet", "--line-filter=" + json.dumps(files), *paths)
    return len(files)


if __name__ == "__main__":
    try:
        count = check(Path(sys.argv[1]), changed_lines())
    except subprocess.CalledProcessError as error:
        raise SystemExit((error.stdout or "") + (error.stderr or "") or str(error))
    print(f"Native format and readability checks passed for {count} changed files")
