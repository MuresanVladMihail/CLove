"""Build the playable meshes with Blender. Validate before replacing a library."""

import argparse
import json
from pathlib import Path
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
GAME = ROOT / "opt/examples/fh/aurelia"
sys.path[:0] = [str(ROOT / "art/aurelia"), str(ROOT / "tools")]
from check_art import inspect, read_glb
from export import export
from terrace_mesh import textures


def build(which, blender, output):
    palette = json.loads((GAME / "data/palette.json").read_text())
    textures_by_name = textures(palette)
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output) as temp:
        staging = Path(temp)
        widths = {k: v.width / palette["texelsPerMeter"] for k, v in textures_by_name.items()}
        (staging / "tiles.json").write_text(json.dumps(widths))
        subprocess.run(
            [
                blender,
                "--background",
                "--factory-startup",
                "--python-exit-code",
                "1",
                "--python",
                str(HERE / "model.py"),
                "--",
                which,
                str(staging),
            ],
            check=True,
        )
        meshes = json.loads((staging / "models.json").read_text())
        if which == "arena":
            rig = meshes.pop("porter")
            for mode, material in (
                ("petals", "signal"),
                ("gold", "lamp"),
                ("flame", "amber"),
                ("rubber", "rubber"),
                ("reef", "cyan"),
            ):
                variant = dict(rig)
                glass = variant.pop("signal")
                variant[material] = variant.get(material, []) + glass
                meshes["porter_" + mode] = variant
        filename = which + ".glb"
        export(staging, meshes, textures_by_name, filename=filename, pixel_art=True)
        glb = staging / filename
        count, triangles = inspect(*read_glb(glb), palette)
        print(filename, len(meshes), "models,", count, "materials,", triangles, "triangles")
        glb.replace(GAME / "models" / filename)
        (staging / "Station.blend").replace(output / (which + ".blend"))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--blender", default="/Applications/Blender.app/Contents/MacOS/Blender")
    parser.add_argument("--only", choices=["arena", "aurelia"])
    parser.add_argument("--output", type=Path, default=ROOT / "build/expedition")
    args = parser.parse_args()
    for which in [args.only] if args.only else ("arena", "aurelia"):
        build(which, args.blender, args.output.resolve())
