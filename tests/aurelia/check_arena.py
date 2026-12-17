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

# Exercise the real listener setter. Fail before any game source can play
# if startup or a mode change bypasses the requested silence.
VERIFY_MUTE = """
fn love_load() {
    let setGain = love.audio.setGlobalVolume;
    let newSource = love.audio.newSource;
    let muted = false;
    love.audio.setGlobalVolume = fn(gain) {
        assert(gain == 0, "Aurelia must remain muted");
        setGain(gain);
        muted = true;
    };
    love.audio.newSource = fn(path, kind) {
        assert(muted, "Mute the listener before creating game audio");
        return newSource(path, kind);
    };
    let state = aurelia_load();
    assert(muted, "Missing listener mute");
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
        main.write_text(source + VERIFY_MUTE + Path(__file__).with_name("duel_route.fh").read_text())
        for pose in poses:
            render(binary, folder, pose, output)


if __name__ == "__main__":
    check(Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve(), sys.argv[3:] or POSES)
