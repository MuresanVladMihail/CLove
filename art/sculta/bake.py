"""Convert Sculta's indexed, metre-scale GLB into a separate Aurelia mesh library."""

import argparse
from collections import defaultdict
import json
from math import sqrt
from pathlib import Path
import struct
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
GAME = ROOT / "opt/examples/fh/aurelia"
sys.path[:0] = [str(ROOT / "tools"), str(ROOT / "art/aurelia")]
from check_art import attribute, inspect, read_glb, view_bytes
from export import export
from terrace_mesh import textures

MATERIALS = {"brushed_steel": "nickel"}
INDEX_FORMATS = {5121: "<B", 5123: "<H", 5125: "<I"}
KEY_LIGHT = (-0.62, 0.73, 0.29)


def indices(doc, data, part, count):
    if part.get("mode", 4) != 4:
        raise ValueError("Sculta input must contain triangles")
    if "indices" not in part:
        return range(count)
    item = doc["accessors"][part["indices"]]
    if item["type"] != "SCALAR" or item["componentType"] not in INDEX_FORMATS:
        raise ValueError("Expected unsigned indices")
    index = struct.Struct(INDEX_FORMATS[item["componentType"]])
    start = item.get("byteOffset", 0)
    view = view_bytes(doc, data, item["bufferView"])
    stop = start + index.size * item["count"]
    if start < 0 or stop > len(view):
        raise ValueError("Invalid index buffer length")
    values = [i for (i,) in index.iter_unpack(view[start:stop])]
    if not values or max(values) >= count:
        raise ValueError("Invalid vertex index")
    return values


def dot(a, b):
    # Keep the order fixed for byte-identical UVs across Python versions.
    x, y, z = a
    i, j, k = b
    return x * i + y * j + z * k


def unit(vector):
    # Scale before squaring so both tiny bevels and long cables stay in range.
    # math.hypot changed its rounding in Python 3.10.
    scale = max(map(abs, vector))
    if not scale:
        raise ValueError("Degenerate face")
    scaled = tuple(value / scale for value in vector)
    length = scale * sqrt(dot(scaled, scaled))
    return tuple(value / length for value in vector)


def project(points, repeats, material):
    # Local orthonormal coordinates keep oblique cuts at the same texel density.
    origin, b, c = points
    u = unit(tuple(x - y for x, y in zip(b, origin)))
    v = tuple(x - y for x, y in zip(c, origin))
    x, y, z = u
    i, j, k = v
    normal = unit((y * k - z * j, z * i - x * k, x * j - y * i))
    a, b, c = normal
    across = (b * z - c * y, c * x - a * z, a * y - b * x)
    sun = max(0, dot(normal, KEY_LIGHT))
    top = max(0, normal[1])
    shade = (
        0.45 + sun * 0.53 + top * 0.18,
        0.53 + sun * 0.43 + top * 0.18,
        0.63 + sun * 0.37 + top * 0.18,
    )
    color = [min(255, round(channel * 255)) for channel in shade]
    if material in ("cyan", "amber", "alarm", "lamp", "signal"):
        color = [255, 255, 255]
    for point in points:
        uv = [dot(point, axis) * repeats for axis in (u, across)]
        yield (*point, *uv, *color, 255)


def transform(point, node):
    """Expand repeated Sculta parts in glTF scale, rotation, translation order."""
    x, y, z = [v * s for v, s in zip(point, node.get("scale", (1, 1, 1)))]
    i, j, k, w = node.get("rotation", (0, 0, 0, 1))
    u, v, t = 2 * (j * z - k * y), 2 * (k * x - i * z), 2 * (i * y - j * x)
    a, b, c = node.get("translation", (0, 0, 0))
    return (
        a + x + w * u + j * t - k * v,
        b + y + w * v + k * u - i * t,
        c + z + w * t + i * v - j * u,
    )


def convert(source, output, *, group_parts=False):
    if source.resolve() == output.resolve():
        raise ValueError("Keep the original Sculta GLB separate")
    doc, data = read_glb(source)
    if any(
        set(node) - {"name", "mesh", "extras", "rotation", "scale", "translation"}
        for node in doc["nodes"]
    ):
        raise ValueError("Bake transforms into vertices before export")
    palette = json.loads((GAME / "data/palette.json").read_text())
    tiles = textures(palette)
    meshes = {}
    used = {}
    for node in doc["nodes"]:
        model = doc["meshes"][node["mesh"]]
        name = node["name"]
        if group_parts:
            name = name.split("__", 1)[0]
        elif name in meshes:
            raise ValueError(f"Duplicate mesh {name}")
        batches = meshes.setdefault(name, defaultdict(list))
        for part in model["primitives"]:
            raw = doc["materials"][part["material"]]["name"]
            mat = MATERIALS.get(raw, raw)
            if mat not in tiles:
                raise ValueError(f"Map {raw} to a material in data/palette.json")
            used[mat] = tiles[mat]
            repeats = palette["texelsPerMeter"] / tiles[mat].width
            xyz = attribute(doc, data, part["attributes"]["POSITION"], 3)
            xyz = [transform(p, node) for p in xyz]
            order = indices(doc, data, part, len(xyz))
            for start in range(0, len(order), 3):
                face = [xyz[i] for i in order[start : start + 3]]
                batches[mat].extend(project(face, repeats, mat))
    output.parent.mkdir(exist_ok=True, parents=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
        export(Path(tmp), meshes, used, filename=output.name, pixel_art=True)
        built = Path(tmp) / output.name
        counts = inspect(*read_glb(built), palette)
        built.replace(output)
    return counts


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    materials, faces = convert(args.source, args.output)
    print(f"{args.output} · {faces} triangles · {materials} materials")
