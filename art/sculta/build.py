"""Write Sculta source for each maintenance assembly, then export a validated GLB."""

import argparse
import json
from pathlib import Path
import subprocess

from bake import GAME, ROOT, convert, read_glb, view_bytes
from plates import Assembly
from machinery import porter, surveyor, undercarriage, lens, service_head, nailer, grapple
from service import carriage, pallet, cartridge, cabinet, fault, powered, dock, weld
from derelict import station, yard
from hauler import hauler, wheel

OUTPUT = ROOT / "build/sculta"
SCULTA = [
    "npx",
    "-y",
    "--ignore-scripts",
    "sculta-3d@0.4.7",
    "eval",
    "--strict",
    "--scene",
    "--pivot",
    "origin",
]


def build(out):
    OUTPUT.mkdir(parents=True, exist_ok=True)
    palette = json.loads((GAME / "data/palette.json").read_text())
    lines = []
    for model, seed in (
        (porter, 172),
        (surveyor, 219),
        (station, 87),
        (yard, 34),
        (hauler, 318),
        (wheel, 312),
        (undercarriage, 204),
        (pallet, 409),
        (carriage, 413),
        (cartridge, 414),
        (cabinet, 415),
        (fault, 416),
        (powered, 417),
        (dock, 418),
        (weld, 419),
        (service_head, 172),
        (nailer, 421),
        (grapple, 422),
    ):
        part = Assembly(model.__name__, palette, seed)
        model(part)
        lines.extend(part.lines)
    for mode, material in (
        ("petals", "alarm"),
        ("gold", "lamp"),
        ("flame", "amber"),
        ("reef", "cyan"),
        ("rubber", "rubber"),
    ):
        part = Assembly("lens_" + mode, palette, 0)
        lens(part, material)
        lines.extend(part.lines)
    source = OUTPUT / "maintenance.sculta"
    raw = OUTPUT / "maintenance.glb"
    source.write_text("\n".join(lines) + "\n")
    with (OUTPUT / "inspection.log").open("w") as log:
        subprocess.run([*SCULTA, "--out", raw, source], stdout=log, check=True)
    materials, triangles = convert(raw, out, group_parts=True)
    print(
        f"{out.name} · {len(lines)} parts · {materials} materials · {triangles} triangles"
    )


def geometry(path):
    # Pillow and zlib can encode identical pixels differently across platforms.
    doc, data = read_glb(path)
    for model in doc["meshes"]:
        for part in model["primitives"]:
            idx = part["attributes"]["POSITION"]
            buffer = doc["accessors"][idx]["bufferView"]
            material = doc["materials"][part["material"]]["name"]
            yield model["name"], material, view_bytes(doc, data, buffer)


if __name__ == "__main__":
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument(
        "--check", action="store_true", help="Compare without rewriting the game"
    )
    live = GAME / "models/maintenance.glb"
    if args.parse_args().check:
        rebuilt = OUTPUT / "rebuilt.glb"
        build(rebuilt)
        if list(geometry(live)) != list(geometry(rebuilt)):
            raise SystemExit("Sculta geometry changed. Rebuild and review both maps.")
    else:
        build(live)
