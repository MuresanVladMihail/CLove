"""Measure the shipped callbacks from a disposable 1080p copy of Aurelia."""

import argparse
import os
from pathlib import Path
import shutil
import statistics
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
DEMO = ROOT / "opt/examples/fh/aurelia"
BINARY = (ROOT / "build/clove").resolve()
COLD_FRAMES = 60
SAMPLES = 600
FRAME_BUDGET_MS = 16.6
PHASES = ("render", "present", "events", "audio", "limiter")

CALLBACKS = """
let profile = {"frame":0, "physics":0, "wait":0, "stepCount":0};
fn love_load() {
    let start = os_monotonic();
    let state = demo_load();
    if (state.terrace != null) {
        # Profile actual animation. Only the screenshot harness holds time still.
        state.terrace.capture = false;
        state.terrace.hint = 0;
    }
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
    profile.wait = 0;
    profile.stepCount = 0;
    profile.start = os_monotonic();
    demo_update(dt, state);
}
fn love_draw(state) {
    demo_draw(state);
    let elapsed = os_monotonic() - profile.start;
    if (profile.frame > 0) {
        # An update-to-update interval contains the PREVIOUS frame's work.
        print("FRAME ", profile.start - profile.previous, " ",
              profile.work, " ", profile.step, " ", profile.steps, " ",
              profile.elapsed, "\\n");
    }
    profile.elapsed = elapsed;
    profile.work = elapsed - profile.physics - profile.wait;
    profile.step = profile.physics;
    profile.steps = profile.stepCount;
    profile.previous = profile.start;
    profile.frame++;
}
"""


def stage(folder, profile=True):
    for pattern in ("*.fh", "*.wav", "*.glb", "icon.png"):
        for path in DEMO.glob(pattern):
            shutil.copy(path, folder)
    shutil.copytree(DEMO / "data", folder / "data")
    shutil.copytree(DEMO / "scripts", folder / "scripts")
    shutil.copytree(ROOT / "opt/packages/orbit", folder / "packages/orbit")
    (folder / "packages/editor").mkdir()
    shutil.copy(ROOT / "opt/packages/editor/history.fh", folder / "packages/editor")
    config = folder / "config.fh"
    config.write_text(config.read_text().replace("1280", "1920").replace("720", "1080"))
    if not profile:
        return
    main = folder / "main.fh"
    code = main.read_text()
    for callback in ("load", "update", "draw"):
        code = code.replace("fn love_" + callback, "fn demo_" + callback)
    main.write_text(code + CALLBACKS)


def measure(binary, output, phase, warmup=COLD_FRAMES, samples=SAMPLES):
    with tempfile.TemporaryDirectory() as tmp:
        stage(Path(tmp))
        env = dict(
            os.environ,
            CLOVE_SCREENSHOT=str(output),
            CLOVE_SCREENSHOT_FRAME=str(warmup + samples + 1),
            CLOVE_NO_ERROR_SCREEN="1",
            CLOVE_FRAME_TRACE="1",
        )
        for key in ("AURELIA_TEST", "AURELIA_TERRACE", "AURELIA_PHASE"):
            env.pop(key, None)
        if phase is not None:
            env.update(AURELIA_TERRACE="after", AURELIA_PHASE=phase)
        start = time.monotonic()
        result = subprocess.run(
            [binary], cwd=tmp, env=env, text=True, stdout=subprocess.PIPE, timeout=60, check=True
        )
        print("Process including capture (s)", round(time.monotonic() - start, 3))
    lines = result.stdout.splitlines()
    for line in lines:
        if line.startswith(("LOAD ", "Renderer:", "OpenGL ", "TERRACE ")):
            print(line)
    if phase is not None:
        assert "TERRACE after " + phase in lines
    from PIL import Image

    with Image.open(output) as frame:
        assert frame.size == (1920, 1080), frame.size
    rows = [list(map(float, line.split()[1:])) for line in lines if line.startswith("FRAME ")][
        warmup:
    ]
    assert len(rows) == samples
    # The last frame saves the PNG. Its work belongs to the interval after the
    # final update, outside the measured sample. Never filter slow frames.
    timings = [line.split()[1:] for line in lines if line.startswith("PHASE_NS ")]
    assert len(timings) == warmup + samples + 1, len(timings)
    for i, parts in enumerate(timings[warmup:-1]):
        assert len(parts) == len(PHASES)
        phases = {key: int(ns) / 1_000_000 for key, ns in zip(PHASES, parts)}
        assert min(phases.values()) >= 0
        if rows[i][0] * 1000 >= FRAME_BUDGET_MS or i == 0:
            print(f"Native sample {i + 1} (ms)", " ".join(f"{k}={v:.3f}" for k, v in phases.items()))
    return rows


def report(rows):
    for i, label in enumerate(
        ("Frame", "FH + native calls excluding step/finish", "Box3D per frame")
    ):
        values = [row[i] * 1000 for row in rows]
        print(
            label,
            "median %.4f ms, p95 %.4f ms"
            % (statistics.median(values), statistics.quantiles(values, n=100)[94]),
        )
    intervals = [row[0] * 1000 for row in rows]
    print(
        f"Frame max {max(intervals):.4f} ms, "
        f"{sum(t >= FRAME_BUDGET_MS for t in intervals)}/{len(intervals)} intervals >= {FRAME_BUDGET_MS} ms"
    )
    slowest = max(range(len(rows)), key=intervals.__getitem__)
    for i, duration in enumerate(intervals):
        if i == slowest or duration >= FRAME_BUDGET_MS:
            callbacks = rows[i][4] * 1000
            print(
                f"Sample {i + 1} of {len(rows)}: {duration:.4f} ms total, "
                f"{callbacks:.4f} ms update through draw, "
                f"{duration - callbacks:.4f} ms outside those callbacks"
            )
    print("Total simulation ticks", sum(row[3] for row in rows))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", nargs="?", type=Path, default=ROOT / "build/profile.png")
    parser.add_argument("--terrace", choices=("0", "1", "2", "3"), help="Beacon count")
    parser.add_argument("--samples", type=int, default=SAMPLES)
    args = parser.parse_args()
    if args.samples < 2:
        parser.error("--samples requires at least two intervals")
    report(measure(BINARY, args.output.resolve(), args.terrace, samples=args.samples))
