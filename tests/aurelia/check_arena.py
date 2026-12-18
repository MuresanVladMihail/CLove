"""Reproduce the combat gallery with actual FH controls on a disposable copy."""

import os
from pathlib import Path
import subprocess
import sys
import tempfile

from PIL import Image, ImageStat
from compare import compare_samples, sample

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
from profile_aurelia import stage

# Nothing on screen unless the caller asks: CLOVE_HIDDEN=0 shows the window.
os.environ.setdefault("CLOVE_HIDDEN", "1")

# Exercise the real listener and sources while SDL routes test output to dummy.
VERIFY_AUDIO = """
fn love_load() {
    let setGain = love.audio.setGlobalVolume;
    let newSource = love.audio.newSource;
    let enabled = false;
    love.audio.setGlobalVolume = fn(gain) {
        assert(gain > 0 && gain <= 1, "Expected audible listener gain");
        setGain(gain);
        enabled = true;
    };
    love.audio.newSource = fn(path, kind) {
        assert(enabled, "Enable the listener before creating game audio");
        let source = newSource(path, kind);
        assert(love.audio.getVolume(source) > 0, path);
        return source;
    };
    let state = aurelia_load();
    assert(enabled, "Expected sound on startup");
    return state;
}
"""

POSES = (
    "spawn",
    "riveter",
    "muzzle",
    "sights",
    "release",
    "arc",
    "porter",
    "terrace",
    "shield",
    "defeat",
    "victory",
    "scan",
    "crossfire",
    "flank",
    "impact",
    "return",
)


def render(binary, folder, pose, output):
    path = output / f"{pose}.png"
    env = dict(
        os.environ,
        SDL_AUDIODRIVER="dummy",
        DUEL_POSE=pose,
        AURELIA_ARENA="1" if pose=="spawn" else "0",
        CLOVE_SCREENSHOT=str(path),
        CLOVE_SCREENSHOT_FRAME="4",
        CLOVE_NO_ERROR_SCREEN="1",
    )
    for option in ("AURELIA_TEST", "AURELIA_TERRACE", "CLOVE_TEST_INPUT"):
        env.pop(option, None)
    result = subprocess.run(
        [binary],
        cwd=folder,
        env=env,
        text=True,
        timeout=60,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
    )
    success = [line for line in result.stdout.splitlines() if line.startswith(f"DUEL_OK {pose} ")]
    if result.returncode or not success or "ERROR:" in result.stdout or not path.is_file():
        raise SystemExit(f"{pose} failed ({result.returncode})\n{result.stdout}")
    with Image.open(path) as frame:
        assert frame.size == (1920, 1080) and max(ImageStat.Stat(frame).stddev) > 20
    if pose == "flank":
        size = (1920, 1080)
        baseline = ROOT / "docs/expedition/flank.png"
        compare_samples(pose, sample(baseline, size), sample(path, size))
    print(success[0], flush=True)


def check(binary, output, poses):
    output.mkdir(exist_ok=True, parents=True)
    with tempfile.TemporaryDirectory() as temp:
        folder = Path(temp)
        stage(folder, profile=False)
        main = folder / "main.fh"
        source = main.read_text().replace("fn love_update(", "fn island_update(")
        source = source.replace("fn love_load(", "fn aurelia_load(")
        main.write_text(source + VERIFY_AUDIO + Path(__file__).with_name("duel_route.fh").read_text())
        for pose in poses:
            render(binary, folder, pose, output)


if __name__ == "__main__":
    check(Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve(), sys.argv[3:] or POSES)
