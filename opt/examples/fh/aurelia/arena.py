"""Reconstruct the archived Wave 1 yard outside the playable demo.
For playable meshes run python3 -B art/expedition/build.py from the repo root.
"""

import json
from terrace import ROOT, Mesh, textures, export, deck, meadow, water, stack, cloudbank


def facade(m, box):
    x, y, z = box["p"]
    w, h, d = box["half"]
    front = z + d
    m.box("porcelain", x, y, z, 2 * w, 2 * h, 2 * d)
    for height, band, mat in (
        (0.35, 0.7, "marine"),
        (1, 0.48, "flame"),
        (4.95, 0.35, "flame"),
        (5.42, 0.3, "marine"),
    ):
        m.box(mat, x, height, z, 2 * w + 0.035, band, 2 * d + 0.04)
    for col in (1.4, 5.25, 10, 14.95):
        m.box("deck", col, 2.88, front, 0.32, 5.23, 0.3)
        m.box("porcelain", col, 2.88, front + 0.16, 0.22, 5.23, 0.04)
    for col in (6.6, 8.7, 11.35, 13.55):
        m.box("marine", col, 2.3, front, 2.01, 4.58, 0.15)
        m.box("glass", col, 3.8, front + 0.08, 1.66, 0.94, 0.06)
        m.box("deck", col, 1.61, front + 0.08, 1.61, 2.87, 0.06)
        m.box("flame", col, 1, front + 0.126, 1.6, 0.41, 0.044)
        for vent in range(4):
            m.box("marine", col, 2.34 + 0.14 * vent, front + 0.12, 1.13, 0.062, 0.032)
        m.box("reef", col, 4.5, front + 0.14, 0.77, 0.1, 0.13)
    for row, line in enumerate(("1110111", "1010001", "1010010", "1010010", "1110010")):
        for i, bit in enumerate(line):
            if bit == "1":
                m.box("marine", 2.2 + i * 0.4, 3.85 - row * 0.4, front + 0.05, 0.4, 0.4, 0.08)
    m.patch("deck", 8.5, 0.018, -2.5, 15, 5)
    for i in range(14):
        m.patch("flame", 2 + i, 0.023, -0.4, 0.62, 0.18)
    for x in (4, 13.8):
        m.box("marine", x, 7.88, -13, 0.17, 4, 0.17)
        m.box("porcelain", x, 9.25, -13, 0.18, 0.7, 0.18)
        m.box("flame", x, 9.87, -13, 0.23, 0.26, 0.23)
        for y in (8, 8.48):
            m.box("deck", x, y, -13, 1.55, 0.09, 0.13)
    m.box("flame", 5.2, 9.2, -13, 2.3, 0.99, 0.1)
    m.box("porcelain", 4.45, 9.2, -12.94, 0.26, 0.98, 0.05)


def crate(m, box):
    x, h, z = box["p"]
    a, _, b = box["half"]
    m.patch("fern", x, 0.014, z, 2 * a + 0.42, 2 * b + 0.39, 0.71)
    m.box("marine", x, h, z, 2 * a, 2 * h, 2 * b)
    m.box("porcelain", x, h + 0.05, z, 2 * a - 0.22, 2 * h - 0.46, 2 * b + 0.05)
    m.box("flame", x, h * 1.41, z, 2 * a + 0.01, 0.33, 2 * b + 0.061)
    for s in (-1, 1):
        m.box("deck", x + s * (a - 0.23), h, z, 0.19, 2 * h + 0.02, 2 * b + 0.093)
        for side in (-1, 1):
            m.box("marine", x + s * 0.74, h * 0.78, z + side * b, 0.24, 0.18, 0.118)
    for col in range(4):
        m.box("marine", x - 0.37 + col * 0.25, h * 0.66, z, 0.116, 0.065, 2 * b + 0.06)


def yard(m, scene):
    water(m)
    meadow(m)
    deck(m)
    cloudbank(m)
    for box in scene["boxes"]:
        kind = box["kind"]
        if kind == "wall":
            facade(m, box)
        elif kind == "cover":
            crate(m, box)
        elif kind == "ridge":
            x, y, z = box["p"]
            w, h, d = box["half"]
            stack(m, x, z, 2 * w, 2 * d, h * 2)
    for rock in (
        (18, 6, 6, 7, 9),
        (20, 13, 9, 10, 11),
        (20, 23, 9, 11, 7),
        (-6, -18, 8, 7, 8),
        (-12, -23, 6, 6, 6),
        (5, -24, 14, 9, 7),
        (-27, -9, 7, 8, 5),
        (-23, -4, 4, 5, 3),
        (-19, 21, 6, 5, 3),
        (-13, 32, 8, 8, 5),
        (11, 38, 10, 11, 8),
        (-1, 37, 8, 9, 7),
    ):
        stack(m, *rock)
    for x, y, z in ((-19, 13, -30), (-4, 15, -51), (19, 11, -32), (-30, 9, 9)):
        for dx, dy, w, h in ((0, 0, 18, 1), (-1, 1, 12, 1.6), (-3, 2, 5, 1.8), (9, -0.6, 9, 0.3)):
            m.box("cloud", x + dx, y + dy, z, w, h, 4)
    x, _, z = scene["lift"]["foot"]
    for mat, width, y in (("marine", 3, 0.03), ("gold", 2.68, 0.04), ("glass", 2.44, 0.05)):
        m.patch(mat, x, y, z, width, width)
    for s in (-1, 1):
        m.box("gold", x + s * 1.25, 2.8, -4.75, 0.18, 5.6, 0.24)
        for i in range(3):
            m.patch("reef", x + s * 0.18 * i, 0.06, z + 0.17 * i, 0.21, 0.19)
    for i in range(4):
        m.patch("sand", 3, 0.012, 23 + i * 3, 2.5, 3)


def porter(m, visor):
    # Chunky cargo frame with two raised hooks and a separate cannon.
    m.box("rubber", 0, 0.1, 0, 0.78, 0.85, 0.58)
    m.box("fern", 0, 0.26, 0.03, 0.91, 0.7, 0.63)
    m.box("fern", 0, 0.72, 0.03, 0.77, 0.4, 0.57)
    m.box("rubber", 0, 0.709, 0.325, 0.69, 0.27, 0.11)
    m.box(visor, 0, 0.72, 0.391, 0.55, 0.124, 0.035)
    m.box("porcelain", 0, 0.91, 0.08, 0.56, 0.05, 0.38)
    m.box("marine", 0, 0.28, -0.38, 1.03, 0.22, 0.21)
    for s in (-1, 1):
        m.box("flame", s * 0.43, 0.46, -0.35, 0.093, 1.04, 0.115)
        m.box("marine", s * 0.43, 0.975, -0.38, 0.13, 0.114, 0.28)
        m.box("fern", s * 0.514, 0.31, 0, 0.22, 0.35, 0.52)
        m.box("rubber", s * 0.518, 0.05, 0.09, 0.152, 0.39, 0.39)
        m.box("meadow", s * 0.56, 0.31, 0.265, 0.123, 0.114, 0.04)
        m.box("marine", s * 0.227, -0.46, 0, 0.23, 0.56, 0.32)
        m.box("fern", s * 0.227, -0.625, 0.05, 0.29, 0.34, 0.45)
        m.box("rubber", s * 0.227, -0.851, 0.073, 0.33, 0.17, 0.56)
        m.box("porcelain", s * 0.633, 0.35, 0.01, 0.013, 0.21, 0.057)
    m.box("marine", -0.51, 0.02, 0.43, 0.32, 0.32, 0.64)
    m.box("rubber", -0.51, 0.02, 0.75, 0.22, 0.23, 0.21)
    m.box(visor, -0.51, 0.02, 0.86, 0.116, 0.103, 0.02)
    m.box("flame", 0, 0.11, 0.342, 0.66, 0.14, 0.054)
    m.box("porcelain", 0.15, 0.22, 0.37, 0.11, 0.26, 0.025)


def weapon(m, flash):
    # Origin at the shoulder. The muzzle runs along -Z.
    coat = "flame"
    m.box("rubber", 0, 0, -0.52, 0.138, 0.152, 0.59)
    m.box("marine", 0, 0.054, -0.52, 0.156, 0.085, 0.425)
    m.box(coat, 0, 0.038, -0.54, 0.169, 0.103, 0.302)
    m.box("deck", 0, -0.044, -0.52, 0.142, 0.054, 0.349)
    m.box("marine", 0, 0.015, -0.365, 0.174, 0.159, 0.059)
    m.box("rubber", 0, 0.058, -0.359, 0.119, 0.122, 0.085)
    m.box("glass", 0, 0.067, -0.313, 0.097, 0.067, 0.014)
    for i in range(4):
        mat = "reef"
        m.box(mat, -0.032 + i * 0.021, 0.066, -0.304, 0.014, 0.038, 0.006)
        m.box("marine", -0.086, 0.042, -0.627 + i * 0.043, 0.013, 0.033, 0.02)
    for s in (-1, 1):
        m.box("marine", s * 0.053, 0.114, -0.434, 0.023, 0.072, 0.054)
        m.box("reef", s * 0.053, 0.137, -0.405, 0.012, 0.017, 0.007)
        m.box("deck", s * 0.056, 0.015, -0.774, 0.032, 0.105, 0.147)
    m.box("rubber", 0, 0.1, -0.622, 0.046, 0.032, 0.206)
    m.box("marine", 0, 0.12, -0.725, 0.038, 0.075, 0.033)
    m.box("gold", 0, 0.153, -0.707, 0.023, 0.018, 0.01)
    m.box("marine", 0, 0.018, -0.878, 0.089, 0.092, 0.183)
    m.box(coat, 0, 0.019, -0.921, 0.114, 0.114, 0.039)
    m.box("rubber", -0.054, -0.09, -0.663, 0.109, 0.115, 0.18)
    m.box("porcelain", -0.076, -0.131, -0.636, 0.1, 0.096, 0.159)
    if flash:
        glow = "gold"
        m.box(glow, 0, 0.018, -1.056, 0.14, 0.15, 0.192)
        for i in range(3):
            m.box(glow, -0.055 * i, 0.071 + i * 0.05, -1.08, 0.069, 0.075, 0.06)
        m.box("foam", -0.06, 0.078, -0.99, 0.1, 0.104, 0.062)


def scanner(m, heat, flash):
    """Same scanner dimensions as generate.py, with the approved palette and four heat cells."""
    m.box("marine", 0, -0.04, 0.02, 0.22, 0.21, 0.43)
    m.box("porcelain", 0, 0.035, 0.01, 0.228, 0.151, 0.41)
    m.box("flame", 0, 0.052, -0.15, 0.236, 0.153, 0.092)
    m.box("flame", 0, 0.074, 0.152, 0.246, 0.174, 0.159)
    m.box("rubber", 0, 0.165, 0.184, 0.128, 0.021, 0.055)
    for x in (-0.092, 0.092):
        m.box("deck", x, 0.157, 0.186, 0.035, 0.022, 0.097)
    m.box("rubber", 0, 0.08, 0.24, 0.191, 0.129, 0.054)
    m.box("glass", 0, 0.08, 0.269, 0.153, 0.076, 0.013)
    for i in range(4):
        m.box("gold" if i < heat else "reef", -0.05 + 0.034 * i, 0.08, 0.278, 0.021, 0.041, 0.013)
    m.box("deck", -0.12, 0.021, 0, 0.019, 0.035, 0.14)
    for i in range(3):
        m.box("deck", 0, 0.117, -0.049 + i * 0.038, 0.168, 0.026, 0.016)
    m.box("rubber", 0, 0.109, 0.002, 0.112, 0.021, 0.18)
    m.box("reef", 0, 0.123, 0.002, 0.046, 0.01, 0.125)
    m.box("rubber", 0, -0.14, 0.209, 0.179, 0.182, 0.123)
    m.box("porcelain", 0, -0.225, 0.249, 0.217, 0.132, 0.148)
    m.box("flame", 0, -0.307, 0.275, 0.223, 0.142, 0.159)
    if flash:
        for i in range(4):
            m.box("reef", 0, 0.08 + i * 0.045, -0.225 - i * 0.051, 0.18 - i * 0.04, 0.094, 0.088)
        m.box("foam", -0.043, 0.12, -0.221, 0.084, 0.093, 0.075)


def generate():
    palette = json.loads((ROOT / "data/terrace_palette.json").read_text())
    scene = json.loads((ROOT / "data/scenes/arena.json").read_text())
    images = textures(palette)
    meshes = {}

    def new(key):
        mesh = Mesh(images, palette["texelsPerMeter"])
        meshes[key] = mesh.batches
        return mesh

    yard(new("yard"), scene)
    new("sky").box("cloud", 0, 0, 0, 203, 203, 203)
    for visor in ("reef", "gold", "petals", "flame", "rubber"):
        porter(new("porter_" + visor), visor)
    for flash in (True, False):
        suffix = "_fire" if flash else ""
        weapon(new("riveter" + suffix), flash)
        for heat in range(5):
            scanner(new("arc" + str(heat) + suffix), heat, flash)
    for name, mat in (("bolt", "flame"), ("nail", "gold"), ("pulse", "reef")):
        m = new(name)
        m.box(mat, 0, 0, 0, 0.075, 0.075, 0.68)
        m.box("foam", 0, 0, -0.25, 0.092, 0.092, 0.18)
    for name, mat in (("spark", "gold"), ("splash", "reef"), ("dust", "sandstone")):
        m = new(name)
        for i in range(6):
            m.box(mat, ((i * 3) % 7 - 3) * 0.08, (i * 0.08), 0.09 * (i % 3), 0.062, 0.116, 0.062)
    new("mark").box("rubber", 0, 0, 0, 0.09, 0.09, 0.09)
    new("footprint").patch("fern", 0, 0.022, 0, 1.19, 0.85, 0.57)
    archive = ROOT.parents[3] / "build/legacy-arena"
    archive.mkdir(parents=True, exist_ok=True)
    export(archive, meshes, images, filename="arena.glb", pixel_art=True)


if __name__ == "__main__":
    generate()
