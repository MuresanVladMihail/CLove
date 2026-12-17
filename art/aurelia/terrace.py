"""Offline geometry for the single, isolated Station 07 terrace view.

Run with Python and Pillow. Never writes the playable island or its colliders.
"""

import json
from pathlib import Path
from random import Random

from export import export
from terrace_mesh import Mesh, textures
from terrace_props import deck, rover
from terrace_life import garden, life, shore

ROOT = Path(__file__).resolve().parents[2] / "opt/examples/fh/aurelia"
LANDSCAPE = json.loads((ROOT / "data/terrace_landscape.json").read_text())
SEA_M = -0.58
GRID_M = 0.5
GRASS_FRINGE_M = 3 / 16


def grass_lip(mesh, x, z, width, depth, height):
    fringe = GRASS_FRINGE_M
    mesh.box("fern", x, height, z, width + 2 * fringe, 2 * fringe, depth + 2 * fringe)
    mesh.patch("meadow", x, height + fringe + 0.01, z, width, depth)
    rng = Random(x - z)
    for i in range(width):
        if rng.randrange(3) == 0:
            mesh.box(
                "meadow",
                x - width / 2 + i + 0.5,
                height + 0.04,
                z - depth / 2 - fringe,
                0.42,
                0.24,
                0.05,
            )


def stack(mesh, x, z, width, depth, height):
    """Snap the sandstone courses to half metres, varying the exposed shelf."""
    base = -1
    for fraction, loss, material in (
        (0.22, 0, "shale"),
        (0.43, 1, "ochre"),
        (0.51, 1, "sandstone"),
        (0.72, 2, "ochre"),
        (1, 2, "sandstone"),
    ):
        top = round(fraction * height / GRID_M) * GRID_M
        if top <= base:
            continue
        w, d = max(1, width - loss), max(1, depth - loss)
        mesh.box(material, x, (top + base) / 2, z, w, top - base, d, ao=0.79)
        base = top
    grass_lip(mesh, x, z, w, d, height)
    mesh.patch("foam", x, SEA_M + 0.07, z, width + 0.8, depth + 0.8)


def coast(mesh):
    # Headland, twin eastern pillars and the outer reef.
    for feature in LANDSCAPE["headland"] + LANDSCAPE["shelves"]:
        stack(mesh, *feature)
    rng = Random(4)
    for z in range(0, 29):
        if rng.randrange(3):
            x = -7.5 + rng.choice((0, 1, -1, 0.5, -0.5))
            w = rng.choice((0.5, 0.5, 1, 1.5))
            x += (w / 2) % GRID_M
            z += (w / 2) % GRID_M
            mesh.box("ochre", x, 0.25, z, w, 0.5, w, ao=0.76)
            mesh.patch("wash", x + 0.16, 0.012, z + 0.18, w + 0.25, w + 0.24, 0.8)


def cloudbank(mesh):
    # Horizontally layered clouds, deliberately leaving the sun unobstructed.
    for x, y, z, span in LANDSCAPE["clouds"]:
        for left, bottom, width, height in (
            (-8, 0, 9, 0.5),
            (-5, 0.5, 14, 1),
            (-3, 1.5, 9, 1.5),
            (-2, 3, 6, 1),
            (3, 0.1, 12, 0.4),
            (-10, 1, 3, 0.5),
        ):
            x0 = x + (left + width / 2) * span
            z0 = z + (left + width / 2) * span
            y0 = y + (bottom + height / 2) * span
            mesh.panel(
                "cloud",
                (x0 - width * span / 2, y0 - height * span / 2, z0 - width * span / 2),
                (width * span, 0, width * span),
                (0, height * span, 0),
                1,
                0.95,
            )


def bloom(mesh, x, z, scale):
    for i in range(3):
        px, pz = x + 0.23 * i, z + 0.16 * i
        h = (0.28, 0.4, 0.32)[i] * scale
        mesh.box("fern", px, h / 2, pz, 0.0625, h, 0.0625)
        mesh.box("petals", px, h, pz, 0.24 * scale, 0.14 * scale, 0.22 * scale)
        mesh.patch("gold", px, h + 0.08 * scale, pz, 0.084 * scale, 0.08 * scale)


def shrub(mesh, x, z, size):
    mesh.patch("fern", x, 0.007, z, size * 1.35, size, 0.82)
    for side in (-1, 1):
        for i in range(2):
            h = size * (0.35 + 0.19 * i)
            dx = size * (0.36 - 0.18 * i) * side
            mesh.panel(
                "fern", (x, 0.015, z - size * 0.11), (0, 0, size * 0.22), (dx, h, 0), 1, 0.75
            )
            mesh.panel(
                "meadow", (x - size * 0.11, 0.015, z), (size * 0.22, 0, 0), (0, h, dx), 1, 0.75
            )


def meadow(mesh):
    from math import sin

    rng = Random(23)
    mesh.patch("sand", 2, -0.01, 17, 22, 44)
    for row in range(-5, 39):
        center = 1.6 * sin(row * 0.23)
        edge = -8.5 + rng.randrange(-2, 3) * 0.125
        mesh.patch("wash", edge, -0.12, row, 1, 1)
        mesh.panel("wash", (edge - 0.5, -0.12, row - 0.5), (0, 0, 1), (-1, -0.48, 0))
        left = center - 1.6 - rng.randrange(1, 5) * 0.25
        right = center + 1.6 + rng.randrange(1, 5) * 0.25
        beach = edge + rng.randrange(6, 12) * 0.25
        for a, b in ((beach, left), (right, 14)):
            if b <= a:
                continue
            mesh.patch("meadow", (a + b) * 0.5, 0, row, b - a, 1)
    for i in range(94):
        x, z = rng.uniform(-5, 10), rng.uniform(1, 27)
        if abs(x - 1.6 * sin(z * 0.23)) < 3 or (z < 9 and 0 < x < 5):
            continue
        shrub(mesh, x, z, rng.uniform(0.36, 1.06))
        if i % 3 == 0:
            bloom(mesh, x - 0.19, z, rng.uniform(0.62, 1.28))
    for group in ((7, 4, 1.4), (7, 9, 1.15), (-4, 7, 1.18), (6, 2, 1.2), (8, 5, 1.1)):
        bloom(mesh, *group)
    for x, z in ((6.8, 4.7), (7.7, 5.2), (4.5, 16), (5.8, 3), (-4.2, 6)):
        shrub(mesh, x, z, 1.45)
    # Two shallow wheel trails in the sand, leading to the rover.
    for i in range(6):
        for x in (2, 3.8):
            mesh.patch("wash", x - 0.13 * i, 0.01, 7.4 + i * 0.44, 0.34, 0.12, 0.92)


def water(mesh):
    rng = Random(2)
    for x in range(-120, 37, 12):
        for z in range(-45, 112, 12):
            mesh.patch("ocean", x, SEA_M, z, 12, 12)
    for z in range(-30, 56, 2):
        for i, (tag, span) in enumerate((("channel", 27), ("lagoon", 15), ("reef", 6.5))):
            width = span + rng.uniform(-1.5, 1.5)
            mesh.patch(tag, -7 - width / 2, SEA_M + 0.006 * (i + 1), z, width, 2)
    for i in range(222):
        x, z = rng.uniform(-45, -11), rng.uniform(-4, 41)
        length = rng.uniform(0.25, 1.4)
        width = rng.uniform(0.038, 0.145)
        mesh.panel("foam", (x, SEA_M + 0.04, z), (length, 0, length), (-width, 0, width))
    # A trail of broken wave crests follows the low sun down the bay.
    for i in range(48):
        x = rng.uniform(-37, -12)
        z = -5.85 + (7.1 - x) * 0.63 + rng.uniform(-1.6, 1.6)
        mesh.panel("foam", (x, SEA_M + 0.05, z), (0.46, 0, 0.72), (-0.072, 0, 0.046))
    for z in range(36):
        mesh.patch(
            "foam", -9.9 + rng.uniform(-0.24, 0.24), SEA_M + 0.05, z, rng.uniform(0.25, 0.65), 1.25
        )
        if rng.randrange(3):
            mesh.patch("foam", -10.8 + rng.uniform(-0.34, 0.34), SEA_M + 0.042, z, 0.18, 1.25)


def generate():
    palette = json.loads((ROOT / "data/terrace_palette.json").read_text())
    images = textures(palette)
    meshes = {}
    for key, builders in (
        ("terrace", (water, meadow, coast, deck, cloudbank)),
        ("rover", (rover,)),
    ):
        mesh = Mesh(images, palette["texelsPerMeter"])
        for builder in builders:
            builder(mesh)
        meshes[key] = mesh.batches
    for builder in (life, shore, garden):
        for frame in range(4):
            mesh = Mesh(images, palette["texelsPerMeter"])
            builder(mesh, frame)
            meshes[f"{builder.__name__}{frame}"] = mesh.batches
    export(ROOT / "models", meshes, images, filename="terrace.glb", pixel_art=True)


if __name__ == "__main__":
    generate()
