"""Compare the five reference views and replay on macOS and software OpenGL."""

import json
import math
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from PIL import Image, ImageChops, ImageStat

HERE = Path(__file__).resolve().parent
GAME = HERE.parents[1] / "opt/examples/fh/aurelia"
REFERENCE = HERE / "reference"
VIEWS = ("all", "drive", "inside", "complete", "pause")
# Downsample only in the test. Coverage and font rasterization differ by GPU.
SAMPLE_SIZE = (160, 90)
MAX_MEAN_DELTA = 3.0
MAX_POSITION_ERROR_M = 0.01
MAX_CLOCK_ERROR_S = 0.00001


def sample(path, expected_size=(1280, 720)):
    with Image.open(path) as frame:
        assert frame.size == expected_size, (path, frame.size)
        return frame.convert("RGB").resize(SAMPLE_SIZE, Image.Resampling.BOX)


def compare_samples(view, baseline, actual):
    diff = ImageChops.difference(baseline, actual)
    error = max(ImageStat.Stat(diff).mean)
    print(f"{view} max channel mean difference {error:.4f}/255")
    assert error <= MAX_MEAN_DELTA, (view, error)


def compare_view(view, path):
    with Image.open(REFERENCE / (view + ".png")) as baseline:
        compare_samples(view, baseline, sample(path))


def reference_route():
    # Keep the original M4 fixture intact. Before c177d94, FH reinterpreted the
    # sprint integer as a denormal when normalising a diagonal in place. The
    # third leg jumped vertically. Compute the missing translation from recorded
    # controls, independently of the VM and the current tuning file.
    rows = json.loads((REFERENCE / "route.json").read_text())
    jump = 2
    assert rows[jump][1::2] == rows[jump - 1][1::2]
    sprint_mps, ticks, hz, yaw_rad = 8, 24, 60, 0.07
    distance = sprint_mps * ticks / hz
    heading = yaw_rad + math.pi / 4
    for row in rows[jump:]:
        row[1] += distance * math.sin(heading)
        row[3] -= distance * math.cos(heading)
    return rows


def route(binary, folder):
    # Instrument a scratch copy. Never add a test path to the shipping loop.
    for pattern in ("*.fh", "*.glb", "*.wav", "icon.png"):
        for path in GAME.glob(pattern):
            shutil.copy(path, folder)
    (folder / "packages").symlink_to((GAME / "packages").resolve(), target_is_directory=True)
    # PhysFS intentionally refuses symlinked data directories.
    shutil.copytree(GAME / "data", folder / "data")
    with (folder / "checks.fh").open("a") as out:
        out.write("\n" + (HERE / "route.fh").read_text())
    main = folder / "main.fh"
    original = main.read_text()
    hook = "check_scene(g, g.test);"
    assert original.count(hook) == 1
    main.write_text(original.replace(hook, "replayRoute(g);"))
    result = subprocess.run(
        [binary],
        cwd=folder,
        check=True,
        text=True,
        stdout=subprocess.PIPE,
        timeout=30,
        env=dict(
            os.environ,
            AURELIA_TEST="route",
            CLOVE_SCREENSHOT_FRAME="4",
            CLOVE_SCREENSHOT=str(folder / "route.png"),
            CLOVE_NO_ERROR_SCREEN="1",
        ),
    )
    expected = reference_route()
    actual = [
        list(map(float, s.split()[1:]))
        for s in result.stdout.splitlines()
        if s.startswith("ROUTE ")
    ]
    assert len(actual) == len(expected) > 0, actual
    for row, ref in zip(actual, expected):
        assert len(row) == len(ref) == 5 and row[0] == ref[0]
        assert math.dist(row[1:4], ref[1:4]) < MAX_POSITION_ERROR_M, (row, ref)
        assert abs(row[4] - ref[4]) < MAX_CLOCK_ERROR_S, (row, ref)
    print(f"Matched {len(actual)} checkpoints across 228 ticks")


if __name__ == "__main__":
    for state in VIEWS:
        compare_view(state, Path(sys.argv[2]) / (state + ".png"))
    with tempfile.TemporaryDirectory() as tmp:
        route(Path(sys.argv[1]).resolve(), Path(tmp))
