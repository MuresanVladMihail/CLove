"""Build metre-scale components and retain editable Blender collections."""

import json
from pathlib import Path
import sys

import bpy

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
GAME = ROOT / "opt/examples/fh/aurelia"
sys.path[:0] = [str(HERE), str(HERE.parent / "coast")]
from bake import assemble
from storm.exposure import wet_steel
from workspace import layout


def document(name):
    return json.loads((GAME / "data" / (name + ".json")).read_text())


def build(which, stage):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.preferences.filepaths.save_version = 0
    tiles = json.loads((stage / "tiles.json").read_text())
    flank = json.loads((HERE.parent / "coast/data/flank.json").read_text())
    if which == "arena":
        from yard import yard

        parts, lamps, frame = yard(document("scenes/arena"), flank)
    else:
        from island import island

        parts, lamps, frame = island(document("scenes/nivel_01"), flank)
    batches = assemble(parts, document("palette"), tiles, lamps, wet_steel)
    (stage / "models.json").write_text(json.dumps(batches, separators=(",", ":")))
    # Workbench uses the recorded pose. The GLB keeps local actor transforms.
    layout(frame)
    bpy.ops.wm.save_as_mainfile(filepath=str(stage / "Station.blend"), compress=True)


if __name__ == "__main__":
    target, path = sys.argv[-2:]
    build(target, Path(path))
