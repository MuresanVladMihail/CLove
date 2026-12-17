"""Measure the shipped callbacks from a disposable 1080p copy of Aurelia."""

import os
from pathlib import Path
import shutil
import statistics
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
DEMO = ROOT / "opt/examples/fh/aurelia"
BINARY = (ROOT / "build/clove").resolve()
COLD_FRAMES = 60
SAMPLES = 600

CALLBACKS = """
let profile = {"frame":0, "physics":0, "wait":0, "stepCount":0};
fn love_load() {
    let start = os_monotonic();
    let state = demo_load();
    let step = love.scene.step;
    let finish = love.scene.finish;
    love.scene.step = fn() {
        let t = os_monotonic();
        step();
        profile.physics = profile.physics + os_monotonic() - t;
        profile.stepCount++;
    };
    love.scene.finish = fn() {
        let t = os_monotonic();
        finish();
        profile.wait = os_monotonic() - t;
    };
    print("LOAD ", os_monotonic()-start, "\\n");
    return state;
}
fn love_update(dt, state) {
    profile.physics = 0;
    profile.stepCount = 0;
    profile.start = os_monotonic();
    demo_update(dt, state);
}
fn love_draw(state) {
    demo_draw(state);
    let elapsed = os_monotonic() - profile.start;
    if (profile.frame > 0) {
        print("FRAME ", profile.start - profile.previous, " ",
              elapsed - profile.physics - profile.wait, " ",
              profile.physics, " ", profile.stepCount, "\\n");
    }
    profile.previous = profile.start;
    profile.frame++;
}
"""


def stage(folder):
    for pattern in ("*.fh", "*.wav", "*.glb", "icon.png"):
        for path in DEMO.glob(pattern):
            shutil.copy(path, folder)
    shutil.copytree(DEMO / "data", folder / "data")
    shutil.copytree(ROOT / "opt/packages/orbit", folder / "packages/orbit")
    (folder / "packages/editor").mkdir()
    shutil.copy(ROOT / "opt/packages/editor/history.fh", folder / "packages/editor")
    config = folder / "config.fh"
    config.write_text(config.read_text().replace("1280", "1920").replace("720", "1080"))
    main = folder / "main.fh"
    code = main.read_text()
    for callback in ("load", "update", "draw"):
        code = code.replace("fn love_" + callback, "fn demo_" + callback)
    main.write_text(code + CALLBACKS)


def measure():
    output = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else ROOT / "build/profile.png"
    with tempfile.TemporaryDirectory() as tmp:
        stage(Path(tmp))
        env = dict(
            os.environ,
            CLOVE_SCREENSHOT=str(output),
            CLOVE_SCREENSHOT_FRAME=str(COLD_FRAMES + SAMPLES + 1),
            CLOVE_NO_ERROR_SCREEN="1",
        )
        env.pop("AURELIA_TEST", None)
        start = time.monotonic()
        result = subprocess.run(
            [BINARY], cwd=tmp, env=env, text=True, stdout=subprocess.PIPE, timeout=60, check=True
        )
        print("Process including capture (s)", round(time.monotonic() - start, 3))
    lines = result.stdout.splitlines()
    print(next(line for line in lines if line.startswith("LOAD ")))
    rows = [list(map(float, line.split()[1:])) for line in lines if line.startswith("FRAME ")][
        COLD_FRAMES:
    ]
    assert len(rows) == SAMPLES
    for i, label in enumerate(
        ("Frame", "FH + native calls excluding step/finish", "Box3D per frame")
    ):
        values = [row[i] * 1000 for row in rows]
        print(
            label,
            "median %.4f ms, p95 %.4f ms"
            % (statistics.median(values), statistics.quantiles(values, n=100)[94]),
        )
    print("Total simulation ticks", sum(row[3] for row in rows))


if __name__ == "__main__":
    measure()
