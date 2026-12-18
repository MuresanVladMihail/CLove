"""Blender background entry point. Regenerate in a factory-startup process only."""

import json
from pathlib import Path
import sys

import bpy

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))
from bake import assemble, RUST
from porter import porter
from riveter import riveter, impacts, MUZZLE
from forms import Part
from weather import cliffs, sky, water
from terminal import cargo, wall, relay
from workspace import layout
from foreshore import beach, pads, wrack


def build(tmp, output, study):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.preferences.filepaths.save_version = 0
    palette = json.loads((study / "data/palette.json").read_text())
    tiles = json.loads((tmp / "tiles.json").read_text())
    scene = json.loads((ROOT / "opt/examples/fh/aurelia/data/scenes/arena.json").read_text())
    boxes = [box for box in scene["boxes"] if box["kind"] in ("cover", "wall")]
    frame = json.loads((HERE / "data/flank.json").read_text())
    if study != HERE:
        from storm.export_view import trim_yard
        from storm.scene import squall

        parts, lamps, shader = squall(frame, boxes)
        batches = assemble(parts, palette, tiles, lamps, shader)
        trim_yard(batches, frame)
    else:
        parts, lamps = breakwater(frame, boxes)
        batches = assemble(parts, palette, tiles, lamps)
    (tmp / "triangles.json").write_text(json.dumps(batches, separators=(",", ":")))
    layout(frame)
    title = "Squall" if study != HERE else "Breakwater"
    bpy.ops.wm.save_as_mainfile(filepath=str(output / (title + ".blend")), compress=True)


def breakwater(frame, boxes):
    parts = [
        sky(frame["camera"]),
        cliffs(),
        water(frame["camera"]),
        beach(boxes),
        pads(),
        *wrack(),
        relay(),
    ]
    for box in boxes:
        parts.append(wall(box) if box["kind"] == "wall" else cargo(box))
    dome = Part("sky", "Horizon")
    dome.panel("frost", (0, 0, 0), (203, 203, 203))
    parts.append(dome)
    parts.extend(porter())
    parts.extend(riveter())
    parts.extend(impacts())
    lamps = {
        "porter": [((-0.08, 0.649, 0.52), RUST * 1.04, 0.21)],
        "riveter_fire": [(MUZZLE, RUST * 1.72, 0.224)],
        "yard": [((1.85, 5.55, -4.3), RUST * 1.9, 1.77)],
    }
    finishes = {"porter": 0.17, "riveter_fire": 0.044, "yard": 0.6}
    for seed, part in enumerate(parts):
        if part.model in finishes:
            part.scuff(seed, finishes[part.model])
    return parts, lamps


if __name__ == "__main__":
    build(*map(Path, sys.argv[sys.argv.index("--") + 1 :]))
