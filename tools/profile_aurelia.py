"""Measure the shipped callbacks from a disposable 1080p copy of Aurelia.

Hidden by default, like every script that starts clove (CLOVE_HIDDEN=1): its
1080p window is never on screen and takes no focus. A hidden run swaps no
buffers, so the "present" phase times a flush and not the swap a window on
screen waits for. CLOVE_HIDDEN=0 profiles in a window on screen, presentation
included; on someone's computer, only when they agree to it.
"""

import argparse
import os
from pathlib import Path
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
PHASES = ("render", "present", "poll", "dispatch", "audio", "limiter")

CALLBACKS = """
let profile = {"frame":0, "physics":0, "wait":0, "stepCount":0};
fn love_load() {
    let start = os_monotonic();
    let state = demo_load();
    if (os_getenv("PROFILE_DUEL")!=null) {
        love_keypressed(["f9",0,false]);
        print("DUEL active\\n");
    }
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
    if (state.arena!=null) {
        # Walk the center lane, then fire short bursts and reload.
        let a = state.arena;
        let walkTicks = 162;
        let burstTicks = 24;
        if (a.state.tick<walkTicks) { a.key.forward = 1; }
        else {
            a.key.forward = 0;
            a.pitch = -0.05;
            a.key.fire = (a.state.tick % a.rules.hz)<burstTicks;
        }
        a.timer.update(dt,a.simulate);
        if (a.done) { arenaReset(a); }
    }
    else { demo_update(dt, state); }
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
    subprocess.run(["sh", ROOT / "tools/stage_aurelia.sh", DEMO, folder], check=True)
    config = folder / "config.fh"
    config.write_text(config.read_text().replace("1280", "1920").replace("720", "1080"))
    if not profile:
        return
    main = folder / "main.fh"
    code = main.read_text()
    for callback in ("load", "update", "draw"):
        code = code.replace("fn love_" + callback, "fn demo_" + callback)
    main.write_text(code + CALLBACKS)


def measure(binary, output, phase, warmup=COLD_FRAMES, samples=SAMPLES, arena=False):
    with tempfile.TemporaryDirectory() as tmp:
        stage(Path(tmp))
        env = dict(
            os.environ,
            CLOVE_SCREENSHOT=str(output),
            CLOVE_SCREENSHOT_FRAME=str(warmup + samples + 1),
            CLOVE_NO_ERROR_SCREEN="1",
            CLOVE_FRAME_TRACE="1",
        )
        env.setdefault("CLOVE_HIDDEN", "1")
        for key in (
            "AURELIA_TEST",
            "AURELIA_TERRACE",
            "AURELIA_PHASE",
            "AURELIA_ARENA",
            "PROFILE_DUEL",
        ):
            env.pop(key, None)
        if arena:
            env["PROFILE_DUEL"] = "1"
        if phase is not None:
            env.update(AURELIA_TERRACE="after", AURELIA_PHASE=phase)
        # At the 120 FPS cap, a full maintenance run exceeds the short
        # smoke test timeout. Allow slow samples to complete and report them.
        timeout_s = max(60, 30 + (warmup + samples) / 30)
        start = time.monotonic()
        result = subprocess.run(
            [binary], cwd=tmp, env=env, text=True, stdout=subprocess.PIPE, timeout=timeout_s, check=True
        )
        print("Process including capture (s)", round(time.monotonic() - start, 3))
    lines = result.stdout.splitlines()
    for line in lines:
        if line.startswith(("LOAD ", "Renderer:", "OpenGL ", "TERRACE ")):
            print(line)
    if phase is not None:
        assert "TERRACE after " + phase in lines
    if arena:
        assert "DUEL active" in lines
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
    intervals = timings[warmup:-1]
    for phase, values in zip(PHASES, zip(*intervals)):
        costs = [int(value) / 1000 for value in values]
        print(f"Native {phase} median {statistics.median(costs):.1f} µs, p95 {percentile95(costs):.1f} µs")
    for i, parts in enumerate(intervals):
        assert len(parts) == len(PHASES)
        phases = {key: int(ns) / 1_000_000 for key, ns in zip(PHASES, parts)}
        assert min(phases.values()) >= 0
        if rows[i][0] * 1000 >= FRAME_BUDGET_MS or i == 0:
            print(
                f"Native sample {i + 1} (µs)",
                " ".join(f"{k}={v*1000:.1f}" for k, v in phases.items()),
            )
    return rows


def frame_time(ms):
    """Reciprocal of a complete interval. Phase costs are not frame rates."""
    if ms <= 0:
        raise ValueError("Frame duration must be positive")
    return f"{ms:.4f} ms ({1000 / ms:.1f} FPS)"


def percentile95(samples):
    # The small CI smoke runs must never extrapolate past the slowest frame.
    return statistics.quantiles(samples, n=100, method="inclusive")[94]


def report(rows):
    intervals = [row[0] * 1000 for row in rows]
    print(
        "Frame median",
        frame_time(statistics.median(intervals)),
        "p95",
        frame_time(percentile95(intervals)),
    )
    print("Mean throughput %.1f FPS" % (1000 / statistics.mean(intervals)))
    for i, label in enumerate(("FH + native calls excluding step/finish", "Box3D per frame"), 1):
        values = [row[i] * 1_000_000 for row in rows]
        print(
            label,
            "median %.1f µs, p95 %.1f µs" % (statistics.median(values), percentile95(values)),
        )
    print(
        f"Frame max {frame_time(max(intervals))}, "
        f"{sum(t >= FRAME_BUDGET_MS for t in intervals)}/{len(intervals)} intervals >= {frame_time(FRAME_BUDGET_MS)}"
    )
    slowest = max(range(len(rows)), key=intervals.__getitem__)
    for i, duration in enumerate(intervals):
        if i == slowest or duration >= FRAME_BUDGET_MS:
            callbacks = rows[i][4] * 1000
            print(
                f"Sample {i + 1} of {len(rows)}: {frame_time(duration)} total, "
                f"{callbacks*1000:.1f} µs update through draw, "
                f"{(duration - callbacks)*1000:.1f} µs outside those callbacks"
            )
    print("Total simulation ticks", sum(row[3] for row in rows))


if __name__ == "__main__":
    if os.environ.get("CLOVE_HIDDEN", "1") not in ("", "0"):
        print("Hidden run (CLOVE_HIDDEN=1): nothing on screen, and 'present' times no swap;"
              " CLOVE_HIDDEN=0 profiles in a window on screen")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", nargs="?", type=Path, default=ROOT / "build/profile.png")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--arena", action="store_true", help="Profile live combat in the yard")
    mode.add_argument("--terrace", choices=("0", "1", "2", "3"), help="Beacon count")
    parser.add_argument("--samples", type=int, default=SAMPLES)
    args = parser.parse_args()
    if args.samples < 2:
        parser.error("--samples requires at least two intervals")
    report(
        measure(BINARY, args.output.resolve(), args.terrace, samples=args.samples, arena=args.arena)
    )
