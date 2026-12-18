"""Prove the Clang gates reject fresh violations and ignore untouched lines."""

import os
from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0, "tools")
from check_native import changed_lines, check, git


def check_review_boundaries():
    # Simulate the upstream FH sync while a separate engine change is pending.
    engine = Path("src/main.c")
    font = Path("src/font.c")
    runtime = Path("src/3rdparty/FH/src/compiler.c")
    runtime.parent.mkdir(parents=True)
    git("init", "-q")
    engine.write_text("int original;\n")
    runtime.write_text("int original;\n")
    font.write_text("int oldFont;\n")
    git("add", "src")
    base = git("write-tree").strip()
    runtime.write_text("int upstream;\n")
    font.write_text("int retainedFont;\n")
    engine.write_text("int game;\n")
    git("add", "src")
    upstream = git("write-tree").strip()
    assert dict(changed_lines(base, upstream)) == {str(engine): [[1, 1]]}
    # Even freshly merged engine files must reject a new local change.
    font.write_text("int retainedFont;\nint localEdit;\n")
    assert dict(changed_lines(base, upstream)) == {str(engine): [[1, 1]], str(font): [[2, 2]]}
    font.write_text("int retainedFont;\n")
    # Reverting an upstream line is still a new change on the game branch.
    runtime.write_text("int original;\n")
    assert dict(changed_lines(base, upstream)) == {
        str(engine): [[1, 1]],
        str(runtime): [[1, 1]],
    }


with tempfile.TemporaryDirectory() as repo:
    root = Path.cwd()
    try:
        os.chdir(repo)
        check_review_boundaries()
    finally:
        os.chdir(root)

# Keep the fixture under the project so both tools discover the real policies.
with tempfile.TemporaryDirectory(dir=".") as scratch:
    path = Path(scratch) / "probe.c"
    path.write_text(
        "int bad( void ){return 0;}\n"
        "int magic(int n) { return n * 79; }\n"
        "int long_body(int n) {\n" + "    ++n;\n" * 41 + "    return n;\n}\n"
        "int normal(int n) { return n + 1; }\n"
    )
    lines = len(path.read_text().splitlines())
    check(Path(sys.argv[1]), [(str(path), [[lines, lines]])])
    for first, last, name in [
        (1, 1, "clang-format-violations"),
        (2, 2, "readability-magic-numbers"),
        (3, lines, "readability-function-size"),
    ]:
        try:
            check(Path(sys.argv[1]), [(str(path), [[first, last]])])
        except subprocess.CalledProcessError as error:
            diagnostics = error.stdout + error.stderr
            if name not in diagnostics:
                raise SystemExit(diagnostics)
        else:
            raise SystemExit(f"{name} accepted a violation on line {first}")
    print("Native format, magic number, function length and line filter probes passed")
