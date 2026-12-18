"""Run shift regressions on a disposable copy using the packaged game's scripts."""

import os
from pathlib import Path
import subprocess
import sys
import tempfile

from capture_shift import prepare

# Nothing on screen unless the caller asks: CLOVE_HIDDEN=0 shows the window.
os.environ.setdefault("CLOVE_HIDDEN", "1")


def check(binary, folder):
    prepare(folder)
    with (folder / "game/checks.fh").open("a") as out:
        out.write("\n" + Path(__file__).with_name("shift.fh").read_text())
    env = dict(os.environ, SDL_AUDIODRIVER="dummy", AURELIA_TEST="shift",
               CLOVE_NO_ERROR_SCREEN="1", CLOVE_SCREENSHOT_FRAME="4",
               CLOVE_SCREENSHOT=str(folder / "shift.png"))
    result = subprocess.run([binary], env=env, cwd=folder, text=True, timeout=90,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    if result.returncode or "CLOVE_SHIFT_OK" not in result.stdout:
        raise SystemExit(result.stdout + "\nShift regression failed")
    print("Station 07 freight, obstruction, F9, repairs, scan and restart passed")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        check(Path(sys.argv[1]).resolve(), Path(tmp))
