"""Prove the Clang gates reject fresh violations and ignore untouched lines."""

from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0, "tools")
from check_native import check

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
