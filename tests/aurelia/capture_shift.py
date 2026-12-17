"""Reproduce the two freight runs and power repairs from unmodified island inputs."""

import argparse
import math
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
GAME = ROOT / "opt/examples/fh/aurelia"
# Tick number, camera XZ and point to look at. The observer moves only after
# simulation so staging a shot cannot block a machine or advance the work.
PICKUP = (-5.35, 11.9, -2.5, 0.79, 9.73)
DOCK = (-5.8, -3.2, -2.5, 0.76, -4.46)
PANEL = (-0.88, -4.2, 0.32, 0.96, -6.42)
SHOTS = {
    "01-pickup": (184, PICKUP),
    "02-lift": (334, PICKUP),
    "03-transit": (686, (0.25, -0.75, -2.5, 0.96, 1.98)),
    "04-delivery": (990, DOCK),
    "05-release": (1200, DOCK),
    "06-grip": (2260, (-5.17, -4.03, -2.77, 0.88, -5.42)),
    "07-cartridge": (2388, (-5.17, -4.03, -2.77, 0.88, -6.2)),
    "08-offline": (1520, PANEL),
    "09-repair": (2933, PANEL),
    "10-powered": (3410, PANEL),
    "11-return": (3520, PICKUP),
    "12-second": (5005, (-1.08, -13.2, 0.18, 0.96, -15.68)),
    "14-insert": (2826, (-0.75, -8.7, 0.18, 1.02, -6.7)),
    "15-quay": (1089, (-1.24, 15.92, 0.45, 0.95, 12.9)),
    "13-rounds": (6540, (-3.81, -3, 0.0, 1.21, -9.93)),
}


def prepare(folder):
    for pattern in ("*.fh", "*.glb", "*.wav", "icon.png"):
        for path in GAME.glob(pattern):
            shutil.copyfile(path, folder / path.name)
    for name in ("data", "scripts", "packages"):
        shutil.copytree(GAME / name, folder / name)
    main = folder / "main.fh"
    source = main.read_text()
    hook = "check_scene(g, g.test);"
    assert source.count(hook) == 1
    main.write_text(source.replace(hook, "observeShift(g);"))


def capture(binary, output, folder, name):
    frame, (x, z, tx, ty, tz) = SHOTS[name]
    yaw = math.atan2(tx - x, z - tz)
    pitch = math.atan2(ty - 1.68, math.hypot(tx - x, tz - z))
    (folder / "checks.fh").write_text((GAME / "checks.fh").read_text() + f"""
fn observeShift(g) {{
    advance(g,{frame},0,0);
    love.scene.place(g.player,{x},0.9,{z},0,1);
    g.yaw={yaw};
    g.pitch={pitch};
}}
""")
    shot = output / (name + ".png")
    env = dict(os.environ, SDL_AUDIODRIVER="dummy", AURELIA_TEST="observer", CLOVE_NO_ERROR_SCREEN="1",
               CLOVE_SCREENSHOT_FRAME="4", CLOVE_SCREENSHOT=str(shot))
    subprocess.run([binary], check=True, cwd=folder, env=env, timeout=45, stdout=subprocess.DEVNULL)
    print(name, frame, flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("shots", nargs="*")
    parser.add_argument("--binary", type=Path, default=ROOT / "build/clove")
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        prepare(folder)
        config = folder / "config.fh"
        config.write_text(config.read_text().replace("1280", "1920").replace("720", "1080"))
        for shot in args.shots or SHOTS:
            capture(args.binary.resolve(), args.output.resolve(), folder, shot)
