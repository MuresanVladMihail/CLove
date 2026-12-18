"""Render both sides of the comparison from one immutable camera."""

import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile

from PIL import ImageChops, ImageStat
from compare import compare_samples, sample

ROOT = Path(__file__).resolve().parents[2]
GALLERY = ROOT / "docs/terrace"
CAPTURE_SIZE = (1920, 1080)
sys.path.insert(0, str(ROOT / "tools"))
from profile_aurelia import measure, report, stage

# Nothing on screen unless the caller asks: CLOVE_HIDDEN=0 shows the window.
os.environ.setdefault("CLOVE_HIDDEN", "1")

CONTROLS = """
fn terraceInputTest(g) {
    let untouched = sceneText(g.layout.document);
    let elapsed = g.clock;
    love_keypressed(["f7",0,false]);
    let t = g.terrace;
    assert(t.after && t.phase == 0 && visibleGroups(t) == 3);
    love_keypressed(["tab",0,false]);
    assert(!t.after);
    love_keypressed(["right",0,false]);
    love_update(12,g);
    assert(t.phase == 0.5 && t.hint == 0);
    love_update(12,g);
    assert(t.phase == 1 && visibleGroups(t) == 2);
    love_keypressed(["3",0,false]);
    assert(t.phase == 2 && visibleGroups(t) == 1);
    love_keypressed(["4",0,false]);
    assert(t.phase == 3 && visibleGroups(t) == 0);
    love_keypressed(["left",0,false]);
    love_update(24,g);
    assert(t.phase == 2);
    love_keypressed(["f7",0,false]);
    assert(g.terrace == null && g.clock == elapsed);
    assert(untouched == sceneText(g.layout.document));
    println("TERRACE_CONTROLS_OK");
}
"""


def render(binary, folder, output, phase, mode):
    png = output / f"{mode}-{phase}.png"
    env = dict(
        os.environ,
        AURELIA_TERRACE=mode,
        AURELIA_PHASE=str(phase),
        CLOVE_SCREENSHOT=str(png),
        CLOVE_SCREENSHOT_FRAME="4",
        CLOVE_NO_ERROR_SCREEN="1",
    )
    env.pop("AURELIA_TEST", None)
    result = subprocess.run(
        [binary], cwd=folder, env=env, stdout=subprocess.PIPE, text=True, timeout=40
    )
    if result.returncode or f"TERRACE {mode} {phase}" not in result.stdout:
        raise SystemExit(result.stdout + f"Failed to render {png}")
    return sample(png, CAPTURE_SIZE)


def different(a, b):
    delta = ImageStat.Stat(ImageChops.difference(a, b)).mean
    assert max(delta) > 5, f"Nearly identical frames {delta}"


def review(binary, output):
    if output.resolve() in (GALLERY.resolve(), (ROOT / "docs/expedition").resolve()):
        raise SystemExit("Capture to a separate directory to preserve the review images")
    output.mkdir(exist_ok=True, parents=True)
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        stage(folder, profile=False)
        previous = {}
        for phase in range(4):
            pair = {}
            for mode in ("before", "after"):
                pair[mode] = render(binary, folder, output, phase, mode)
                gallery = GALLERY if mode == "before" else ROOT / "docs/expedition"
                reference = gallery / f"after-{phase}.png"
                compare_samples(reference.name, sample(reference, CAPTURE_SIZE), pair[mode])
                if phase:
                    different(previous[mode], pair[mode])
            different(pair["before"], pair["after"])
            previous = pair
        main = folder / "main.fh"
        hook = "    terraceCapture(g);"
        code = main.read_text()
        assert code.count(hook) == 1
        main.write_text(code.replace(hook, "    terraceInputTest(g);") + CONTROLS)
        result = subprocess.run(
            [binary],
            cwd=folder,
            stdout=subprocess.PIPE,
            text=True,
            timeout=40,
            env=dict(
                os.environ,
                CLOVE_SCREENSHOT=str(folder / "exit.png"),
                CLOVE_SCREENSHOT_FRAME="4",
                CLOVE_NO_ERROR_SCREEN="1",
            ),
        )
        if result.returncode or "TERRACE_CONTROLS_OK" not in result.stdout:
            raise SystemExit(result.stdout + "Failed to verify terrace controls")
        # Smoke-test the profiler on software GL too. Only M4 runs measure the budget.
        rows = measure(binary, folder / "profile.png", "2", warmup=2, samples=6)
        for interval, work, physics, ticks, elapsed in rows:
            assert 0 < work <= elapsed <= interval
            assert physics == ticks == 0
        report(rows)
    print("Terrace controls, 24 s interpolation, ambient life and 4 pairs of 1080p views passed")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    review(args.binary.resolve(), args.output.resolve())
