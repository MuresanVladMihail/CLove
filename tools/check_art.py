"""Validate the playable island, arena and the archived terrace."""

import io
import json
import math
from pathlib import Path
import re
import struct
import sys

from PIL import Image

from check_game import GAME, document

TEXELS_PER_METRE = 16
MIN_TONES, MAX_TONES = 4, 6
NEAREST, NEAREST_MIPMAP_LINEAR = 9728, 9986
GL_FLOAT, TRIANGLES = 5126, 4
# Subtracting nearby float32 world positions loses precision far from the origin.
FLOAT32_TOLERANCE = 0.001
HEADER = struct.Struct("<4sIII4s")
CHUNK = struct.Struct("<I4s")


def read_glb(path):
    data = path.read_bytes()
    tag, version, length, size, kind = HEADER.unpack_from(data)
    if (tag, version, length, kind) != (b"glTF", 2, len(data), b"JSON"):
        raise ValueError("invalid GLB 2.0 header")
    offset = HEADER.size + size
    length, kind = CHUNK.unpack_from(data, offset)
    binary = memoryview(data)[offset + CHUNK.size :]
    if kind != b"BIN\0" or length != len(binary):
        raise ValueError("invalid binary chunk")
    return json.loads(data[HEADER.size : offset]), binary


def palette_colors(palette):
    if palette["texelsPerMeter"] != TEXELS_PER_METRE:
        raise ValueError(f"texelsPerMeter must be {TEXELS_PER_METRE}")
    result = {}
    if not isinstance(palette["materials"], dict) or not palette["materials"]:
        raise ValueError("materials must be a non-empty palette map")
    for name, tones in palette["materials"].items():
        if not isinstance(tones, list) or not MIN_TONES <= len(tones) <= MAX_TONES:
            raise ValueError(f"{name} needs {MIN_TONES}–{MAX_TONES} tones")
        if not all(
            isinstance(tone, str) and re.fullmatch("#[0-9a-fA-F]{6}", tone) for tone in tones
        ):
            raise ValueError(f"{name} contains an invalid #RRGGBB tone")
        colors = {tone.upper() for tone in tones}
        if len(colors) != len(tones):
            raise ValueError(f"{name} has duplicate tones")
        result[name] = colors
    return result


def view_bytes(glb, binary, index):
    view = glb["bufferViews"][index]
    offset, size = view.get("byteOffset", 0), view["byteLength"]
    if view["buffer"] != 0 or offset < 0 or size <= 0 or offset + size > len(binary):
        raise ValueError(f"invalid embedded bufferView {index}")
    return binary[offset : offset + size]


def image_size(glb, binary, image, palette):
    name = image["name"]
    if name not in palette:
        raise ValueError(f"{name} has no palette")
    with Image.open(
        io.BytesIO(view_bytes(glb, binary, image["bufferView"])), formats=["PNG"]
    ) as source:
        colors = set()
        for r, g, b, alpha in source.convert("RGBA").getdata():
            if alpha == 0:
                continue
            if alpha != 255:
                raise ValueError(f"{name} texture expects opaque tones or transparent cutouts")
            colors.add((r, g, b))
            if len(colors) > MAX_TONES:
                raise ValueError(f"{name} texture exceeds {MAX_TONES} tones")
        if len(colors) < MIN_TONES:
            raise ValueError(f"{name} texture has fewer than {MIN_TONES} tones")
        extra = {"#%02X%02X%02X" % color for color in colors} - palette[name]
        if extra:
            raise ValueError(f"{name} texture uses unlisted tones {sorted(extra)}")
        return source.size


def material_sizes(glb, binary, palette):
    sizes = [image_size(glb, binary, image, palette) for image in glb["images"]]
    result = []
    for material in glb["materials"]:
        name = material["name"]
        slot = material["pbrMetallicRoughness"]["baseColorTexture"]
        texture = glb["textures"][slot["index"]]
        index = texture["source"]
        if glb["images"][index]["name"] != name:
            raise ValueError(f"{name} texture and material names differ")
        if "sampler" not in texture or not glb.get("samplers"):
            raise ValueError(f"{name} needs an explicit mipmapped sampler")
        sampler = glb["samplers"][texture["sampler"]]
        if sampler.get("magFilter") != NEAREST or sampler.get("minFilter") != NEAREST_MIPMAP_LINEAR:
            raise ValueError(f"{name} requires nearest magnification and mipmapped minification")
        result.append(sizes[index])
    return result


def attribute(glb, binary, index, dimensions):
    accessor = glb["accessors"][index]
    if accessor["componentType"] != GL_FLOAT or accessor["type"] != f"VEC{dimensions}":
        raise ValueError(f"accessor {index} must be a float VEC{dimensions}")
    unpack = struct.Struct(f"<{dimensions}f")
    view = accessor["bufferView"]
    buf = view_bytes(glb, binary, view)
    stride = glb["bufferViews"][view].get("byteStride", unpack.size)
    start, count = accessor.get("byteOffset", 0), accessor["count"]
    if (
        start < 0
        or stride < unpack.size
        or count <= 0
        or start + (count - 1) * stride + unpack.size > len(buf)
    ):
        raise ValueError(f"accessor {index} outside vertex buffer")
    return [unpack.unpack_from(buf, start + i * stride) for i in range(count)]


def double_area(p, q, r):
    # Magnitude of the cross product, also valid for arbitrarily rotated faces.
    a, b, c = (x - y for x, y in zip(q, p))
    d, e, f = (x - y for x, y in zip(r, p))
    return math.hypot(b * f - c * e, c * d - a * f, a * e - b * d)


def check_triangle(xyz, uv, label, triangle):
    area = double_area(*xyz)
    pixel_area = double_area(*uv)
    if not (area > 0 and pixel_area > 0):
        raise ValueError(f"{label} triangle {triangle} has a collapsed face or UV")
    # Surface area alone misses a texture stretched in one direction and
    # compressed by the same factor in the other. Check all three edges too.
    densities = [math.sqrt(pixel_area / area)]
    densities.extend(math.dist(uv[i], uv[i - 1]) / math.dist(xyz[i], xyz[i - 1]) for i in range(3))
    for density in densities:
        if not math.isclose(density, TEXELS_PER_METRE, rel_tol=FLOAT32_TOLERANCE):
            raise ValueError(
                f"{label} triangle {triangle} has {density:.4g} texels/m, expected {TEXELS_PER_METRE}"
            )


def inspect(glb, binary, palette):
    sizes = material_sizes(glb, binary, palette_colors(palette))
    triangles = 0
    for mesh in glb["meshes"]:
        for part in mesh["primitives"]:
            if "indices" in part or part.get("mode", TRIANGLES) != TRIANGLES:
                raise ValueError(f"{mesh['name']} expects non-indexed triangles")
            material = part["material"]
            label = f"{mesh['name']}/{glb['materials'][material]['name']}"
            w, h = sizes[material]
            attrs = part["attributes"]
            positions = attribute(glb, binary, attrs["POSITION"], 3)
            coords = attribute(glb, binary, attrs["TEXCOORD_0"], 2)
            if len(positions) % 3 or len(coords) != len(positions):
                raise ValueError(f"{label} vertex counts do not match")
            for i in range(0, len(positions), 3):
                uv = [(u * w, v * h, 0) for u, v in coords[i : i + 3]]
                check_triangle(positions[i : i + 3], uv, label, i // 3)
                triangles += 1
    if not triangles:
        raise ValueError("no textured triangles")
    return len(sizes), triangles


def check(game):
    for name in ("aurelia.glb", "arena.glb", "terrace.glb", "maintenance.glb"):
        profile = "terrace_palette.json" if name == "terrace.glb" else "palette.json"
        palette = document((game / "data" / profile).read_text())
        glb, binary = read_glb(game / "models" / name)
        materials, triangles = inspect(glb, binary, palette)
        print(f"{name}: {materials} materials, {triangles} triangles at {TEXELS_PER_METRE} texels/m")


if __name__ == "__main__":
    try:
        check(GAME)
    except (OSError, ValueError, TypeError, IndexError, KeyError, struct.error) as error:
        sys.exit(f"Aurelia art and data/palette.json: {error}")
