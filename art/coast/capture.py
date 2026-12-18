"""Replay one F9 frame in CLove across two visual treatments. No writes in the playable demo."""

import argparse
import json
import os
from pathlib import Path
import shutil
import statistics
import subprocess
import sys
import tempfile

from PIL import Image, ImageChops, ImageStat

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from check_art import inspect, read_glb
from profile_aurelia import COLD_FRAMES, FRAME_BUDGET_MS, PHASES, frame_time, percentile95, stage

# Nothing on screen unless the caller asks: CLOVE_HIDDEN=0 shows the window.
os.environ.setdefault("CLOVE_HIDDEN", "1")

ROUTE = ROOT / "tests/aurelia/duel_route.fh"
PROBE = """
    let draw = love.scene.draw;
    love.scene.draw = fn(mesh,x,y,z,yaw,pitch,size,layer) {
        print("OBJECT ",mesh," ",x," ",y," ",z," ",yaw," ",pitch," ",size," ",layer,"\\n");
        draw(mesh,x,y,z,yaw,pitch,size,layer);
    };
    let finish = love.scene.finish;
    love.scene.finish = fn() {
        finish();
        love.scene.draw = draw;
        love.scene.finish = finish;
    };
    print("CAMERA ",a.p[0]," ",a.eye," ",a.p[2]," ",a.yaw," ",a.pitch," ",a.clock," ",a.walk,"\\n");
    for(let i=0;i<len(a.state.bots);i++){
        let b=a.state.bots[i];
        print("PORTER ",b.x," ",b.y," ",b.z," ",b.yaw," ",b.flinch," ",arenaVisor(b),"\\n");
    }
"""
TIMER = """
let previousStart = null;
fn love_update(dt,g) {
    let now = os_monotonic();
    if (previousStart!=null) { print("INTERVAL ",now-previousStart,"\\n"); }
    previousStart = now;
    replay(dt,g);
}
"""


def prepare(folder):
    stage(folder, profile=False)
    main = folder / "main.fh"
    source = main.read_text().replace("fn love_update(", "fn island_update(")
    replay = ROUTE.read_text().replace("fn love_update(", "fn replay(")
    marker = '    print("DUEL_OK '
    assert replay.count(marker) == 1
    main.write_text(source + "\n" + replay.replace(marker, PROBE + marker) + TIMER)


def measure(log, samples):
    intervals = [float(s.split()[1]) * 1000 for s in log if s.startswith("INTERVAL ")][COLD_FRAMES:]
    timings = [s.split()[1:] for s in log if s.startswith("PHASE_NS ")][COLD_FRAMES:-1]
    assert len(intervals) == samples == len(timings)
    misses = [i for i, t in enumerate(intervals) if t >= FRAME_BUDGET_MS]
    print(f"{len(misses)} over {frame_time(FRAME_BUDGET_MS)}")
    slowest = intervals.index(max(intervals))
    costs = [int(value) / 1000 for value in timings[slowest]]
    print("Slowest interval, native phase costs (µs)", dict(zip(PHASES, costs)))
    print(
        f"{samples} intervals, {1000/statistics.mean(intervals):.1f} FPS,",
        "median",
        frame_time(statistics.median(intervals)),
        "p95",
        frame_time(percentile95(intervals)),
        "max",
        frame_time(max(intervals)),
    )


def render(binary, folder, path, samples):
    frames = COLD_FRAMES + samples + 1 if samples else 4
    env = {k: v for k, v in os.environ.items() if not k.startswith(("AURELIA_", "CLOVE_TEST_"))}
    env.update(
        DUEL_POSE="flank",
        CLOVE_SCREENSHOT=str(path),
        CLOVE_NO_ERROR_SCREEN="1",
        CLOVE_SCREENSHOT_FRAME=str(frames),
    )
    if samples:
        env["CLOVE_FRAME_TRACE"] = "1"
    result = subprocess.run(
        [binary],
        cwd=folder,
        env=env,
        text=True,
        timeout=90,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
    )
    log = result.stdout.splitlines()
    state = [s for s in log if s.startswith(("CAMERA ", "PORTER ", "DUEL_OK "))]
    if result.returncode or "ERROR:" in result.stdout or len(state) != 5 or not path.is_file():
        raise SystemExit(
            f"CLove {path.name} exited ({result.returncode}) before capture\n{result.stdout[-1200:]}"
        )
    print(path, *state, sep="\n")
    poses = [s.split()[1:] for s in log if s.startswith("OBJECT ")]
    assert poses and any(p[0] == "riveter_fire" for p in poses)
    reference = {
        "camera": list(map(float, state[0].split()[1:6])),
        "draws": [[mesh, *map(float, args)] for mesh, *args in poses],
    }
    path.with_suffix(".json").write_text(json.dumps(reference, indent=2) + "\n")
    with Image.open(path) as image:
        assert image.size == (1920, 1080) and max(ImageStat.Stat(image).stddev) > 20
    if samples:
        path.with_suffix(".log").write_text(result.stdout)
        measure(log, samples)
    return state, reference


def validate_study(study):
    palette = json.loads((study / "data/palette.json").read_text())
    glb, binary = read_glb(study / "coast.glb")
    materials, triangles = inspect(glb, binary, palette)
    reference = json.loads((HERE / "data/flank.json").read_text())
    names = {m["name"] for m in glb["meshes"]}
    missing = {row[0] for row in reference["draws"]} - names
    assert not missing, f"Missing models in the recorded view: {missing}"
    print(f"Coast study, {materials} materials, {triangles} triangles at 16 texels/m")


def check_visor(output):
    with Image.open(output / "standard.png") as original, Image.open(output / "after.png") as study:
        diff = ImageChops.difference(original.convert("RGB"), study.convert("RGB"))
        w, h = diff.size
        # The same radar is drawn in both versions. Ignore the edges of its quadrant.
        if diff.crop((3 * w // 4, 0, w, h // 3)).getbbox():
            raise SystemExit("The visor changed the radar")
        if not diff.crop((0, 3 * h // 4, w // 3, h)).getbbox():
            raise SystemExit("The visor failed to replace the vitals")


def compare_images(output):
    with Image.open(output / "before.png") as original, Image.open(output / "after.png") as study:
        diff = ImageChops.difference(original.convert("RGB"), study.convert("RGB"))
        if max(ImageStat.Stat(diff).mean) < 10:
            raise SystemExit("The replacement did not change the view")


def install(folder, study):
    validate_study(study)
    shutil.copyfile(study / "coast.glb", folder / "models/arena.glb")
    profile = json.loads((study / "data/sky.json").read_text())
    profile["rain"] = {"fps": 8, "frames": 4}
    (folder / "data/sky.json").write_text(json.dumps(profile))


def capture(binary, output, samples, reference_only, storm, playable=False):
    output.mkdir(exist_ok=True, parents=True)
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        prepare(folder)
        if playable:
            render(binary, folder, output / "playable.png", samples)
            return
        # Replay the archived Wave 1 yard, even after the playable art changes.
        reference = HERE / "reference"
        shutil.copyfile(reference / "arena.glb", folder / "models/arena.glb")
        for name in ("arena_view.fh", "arena_hud.fh"):
            shutil.copyfile(reference / name, folder / "game/arena" / name)
        shutil.copyfile(reference / "sky.json", folder / "data/sky.json")
        # Keep the current controller's socket data alongside the archived HUD.
        view = folder / "data/duel_view.json"
        current = json.loads(view.read_text())
        current.update(json.loads((reference / "duel_view.json").read_text()))
        view.write_text(json.dumps(current))
        # The archive has no rain meshes. Its camera never submits weather.
        weather = folder / "data/sky.json"
        weather.write_text(
            json.dumps({**json.loads(weather.read_text()), "rain": {"fps": 8, "frames": 4}})
        )
        if storm:
            install(folder, HERE)
        before = render(binary, folder, output / "before.png", samples)
        if reference_only:
            return
        install(folder, HERE / "storm" if storm else HERE)
        if storm:
            standard = render(binary, folder, output / "standard.png", 0)
            if standard != before:
                raise SystemExit("Scene transforms changed before the visor pass")
            shutil.copyfile(HERE / "storm/visor.fh", folder / "game/arena/arena_hud.fh")
        after = render(binary, folder, output / "after.png", samples)
        if before != after:
            raise SystemExit("The camera or gameplay changed between takes")
        compare_images(output)
        if storm:
            check_visor(output)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, default=ROOT / "build/clove")
    parser.add_argument("--output", type=Path)
    parser.add_argument(
        "--storm", action="store_true", help="Compare the first Blender study with the second"
    )
    parser.add_argument("--samples", type=int, default=0)
    parser.add_argument("--reference-only", action="store_true")
    parser.add_argument(
        "--playable", action="store_true", help="Hold the live combat library at tick 227"
    )
    args = parser.parse_args()
    if args.samples and args.samples < 2:
        parser.error("--samples needs at least two intervals")
    output = args.output or ROOT / "build" / ("storm" if args.storm else "coast")
    capture(
        args.binary.resolve(),
        output.resolve(),
        args.samples,
        args.reference_only,
        args.storm,
        args.playable,
    )
