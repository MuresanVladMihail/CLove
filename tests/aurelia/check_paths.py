"""Edit paths through real callbacks, then restart and follow both service robots."""

import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile

from capture_shift import prepare, ROOT

# Nothing on screen unless the caller asks: CLOVE_HIDDEN=0 shows the window.
os.environ.setdefault("CLOVE_HIDDEN", "1")


def play(binary, folder, output, phase):
    env = dict(os.environ, SDL_AUDIODRIVER="dummy", AURELIA_TEST=phase,
               CLOVE_NO_ERROR_SCREEN="1", CLOVE_SCREENSHOT_FRAME="4",
               CLOVE_SCREENSHOT=str(output / f"route-{phase}.png"))
    run = subprocess.run([binary], cwd=folder, env=env, text=True, timeout=60,
                         stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    expected = "CLOVE_ROUTE_RETURN_OK" if phase == "return" else "CLOVE_ROUTE_OK"
    if run.returncode or expected not in run.stdout:
        raise SystemExit(run.stdout + f"\nPath test failed during {phase}")


def check(binary, folder, output=None):
    prepare(folder)
    scene = folder / "data/scenes/nivel_01.json"
    before = json.loads(scene.read_text())
    with (folder / "game/checks.fh").open("a") as out:
        out.write("\n" + Path(__file__).with_name("paths.fh").read_text())
    if output:
        output.mkdir(parents=True, exist_ok=True)
        config = folder / "config.fh"
        config.write_text(config.read_text().replace("1280", "1920").replace("720", "1080"))
        play(binary, folder, output, "before")
    for phase in ("edit", "tech"):
        play(binary, folder, output or folder, phase)
    saved = scene.read_bytes()
    after = json.loads(saved)
    routes = after.pop("paths")
    assert before.pop("paths") == [] and after == before
    assert [r["robot"] for r in routes] == ["e_0056", "e_0057"]
    assert routes[0]["points"][1:-1] == [[-3.75, 0, 2.5], [-4, 0, 0]]
    assert routes[1]["points"][1:-1] == [[-3.75, 0, -10]]
    if output:
        (output / "nivel_01.json").write_bytes(saved)
        play(binary, folder, output, "second")
        play(binary, folder, output, "transit")
        play(binary, folder, output, "empty")
    play(binary, folder, output or folder, "return")
    assert scene.read_bytes() == saved, "Playback rewrote the level"
    print("Path picking, drag, undo, save, restart, inspection and loaded round trip passed")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path, nargs="?", default=ROOT / "build/clove")
    parser.add_argument("--capture", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        check(args.binary.resolve(), Path(tmp), args.capture.resolve() if args.capture else None)
