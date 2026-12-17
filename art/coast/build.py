"""Generate the editable Blender file and pack the study using Aurelia's GLB writer."""

import argparse
import json
from pathlib import Path
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
GAME = ROOT / "opt/examples/fh/aurelia"
sys.path.insert(0, str(GAME))
from export import export
from terrace_mesh import textures


def build(blender, output, study):
    output.mkdir(parents=True, exist_ok=True)
    palette = json.loads((study / "data/palette.json").read_text())
    images = textures(palette)
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp)
        tiles = {key: img.width / palette["texelsPerMeter"] for key, img in images.items()}
        (path / "tiles.json").write_text(json.dumps(tiles))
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
                tmp,
                str(output),
                str(study),
            ],
            check=True,
        )
        meshes = json.loads((path / "triangles.json").read_text())
    rig = meshes.pop("porter")
    for name, signal in (("petals", "signal"), ("flame", "amber"), ("gold", "lamp")):
        variant = dict(rig)
        if signal != "signal":
            variant[signal] = variant.get(signal, []) + variant.pop("signal")
        meshes["porter_" + name] = variant
    # Validate the finished GLB before replacing a previous study.
    sys.path.insert(0, str(ROOT / "tools"))
    from check_art import inspect, read_glb

    with tempfile.TemporaryDirectory(dir=study) as pending:
        path = Path(pending)
        export(path, meshes, images, filename="coast.glb", pixel_art=True)
        staged = path / "coast.glb"
        inspect(*read_glb(staged), palette)
        staged.replace(study / "coast.glb")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--blender", default="/Applications/Blender.app/Contents/MacOS/Blender")
    parser.add_argument("--output", type=Path)
    parser.add_argument(
        "--storm", action="store_true", help="Build the second lighting and equipment study"
    )
    args = parser.parse_args()
    target = HERE / "storm" if args.storm else HERE
    output = args.output or ROOT / "build" / target.name
    build(args.blender, output.resolve(), target)
