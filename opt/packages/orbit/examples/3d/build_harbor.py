"""Rebuild the tiny, vertex-colored Harbor GLB with Python's standard library."""

import json
from math import cos, sin, tau
from pathlib import Path
from struct import pack

models = {}
NAVY = "24334c"
SLATE = "465a6a"
CREAM = "fff4cd"
RED = "ed502e"
GOLD = "ffa126"
GLASS = "51cadd"


def face(mesh, points, color, light=1):
    """Emit a triangle fan. Each face is flat shaded."""
    rgb = tuple(component * light / 255 for component in bytes.fromhex(color))
    for index in range(1, len(points) - 1):
        for point in (points[0], points[index], points[index + 1]):
            models.setdefault(mesh, []).append((*point, *rgb))


def drum(mesh, center, radius, height, color, top=None, sides=8, wheel=False):
    """A tapered column or a wheel with its axle on X."""
    x, y, z = center
    bottom, cap = [], []
    if top is None:
        top = radius
    for ring, level, r in [(bottom, 0, radius), (cap, height, top)]:
        for i in range(sides):
            angle = tau * i / sides
            u, v = cos(angle) * r, sin(angle) * r
            if wheel:
                ring.append((x + level, y + u, z + v))
            else:
                ring.append((x + u, y + level, z + v))
    for i in range(sides):
        shade = 0.79 - 0.17 * cos(tau * (i + 0.5) / sides)
        face(mesh, [bottom[i-1], cap[i-1], cap[i], bottom[i]], color, shade)
    face(mesh, cap, color)
    face(mesh, bottom, color, 0.72)


def box(mesh, center, half, color):
    x, y, z = center
    w, h, d = half
    vertices = [(x + dx, y + dy, z + dz)
                for dy in (-h, h) for dx in (-w, w) for dz in (-d, d)]
    for corners, light in [("0132", 0.6), ("4576", 1),
                           ("0154", 0.92), ("2376", 0.67),
                           ("0264", 0.71), ("1375", 0.85)]:
        face(mesh, [vertices[int(i)] for i in corners], color, 1 if mesh == "sky" else light)


def build_rover():
    box("rover", (0, -0.13, 0), (0.97, 0.18, 1.6), NAVY)
    box("rover", (0, 0.18, 0), (0.97, 0.27, 1.55), GOLD)
    box("rover", (0, 0.71, -0.12), (0.79, 0.34, 0.79), NAVY)
    box("rover", (0, 1.07, -0.12), (0.87, 0.08, 0.88), CREAM)
    box("rover", (0, 0.72, 0.68), (0.7, 0.21, 0.01), GLASS)
    box("rover", (0, 0.1, 1.57), (0.46, 0.12, 0.03), NAVY)
    box("rover", (0, 0.47, 1.13), (0.12, 0.03, 0.42), CREAM)
    for side in (-1, 1):
        box("rover", (0.8 * side, 0.72, -0.12), (0.01, 0.21, 0.62), GLASS)
        box("rover", (0.81 * side, 0.72, -0.22), (0.02, 0.25, 0.05), NAVY)
        box("rover", (0.72 * side, 0.16, 1.57), (0.15, 0.12, 0.05), CREAM)
        for z in (-1.04, 1.04):
            for x, radius, depth, color in [(0.8, 0.5, 0.4, NAVY),
                                              (1.2, 0.32, 0.04, SLATE),
                                              (1.24, 0.18, 0.05, GOLD)]:
                drum("rover", (x * side, -0.34, z), radius, depth * side,
                     color, sides=12, wheel=True)


def build_station():
    for y, base, height, top, color in [(0, 1.26, 0.42, 1.26, SLATE),
                                         (0.42, 1.09, 1.5, 0.94, CREAM),
                                         (1.92, 0.94, 1.37, 0.8, RED),
                                         (3.29, 0.8, 1.3, 0.67, CREAM),
                                         (4.59, 0.88, 0.3, 1.04, NAVY),
                                         (4.89, 0.62, 1, 0.62, "ffda75"),
                                         (5.89, 0.9, 0.69, 0.1, RED),
                                         (6.58, 0.05, 0.52, 0.05, NAVY)]:
        drum("station", (0, y, 0), base, height, color, top)
    box("station", (0.42, 6.93, 0), (0.42, 0.17, 0.025), RED)
    box("station", (0, 0.9, 1), (0.3, 0.51, 0.08), NAVY)
    for i in range(8):
        angle = tau * i / 8
        drum("station", (0.62*cos(angle), 4.89, 0.62*sin(angle)), 0.045, 1, NAVY, sides=4)


def build_landscape():
    # A distant sky box and a low coastline leave the horizon visible.
    box("sky", (0, 0, 0), (90, 90, 90), "78c9ee")
    box("sea", (0, -1.3, 0), (80, 0.2, 80), "199bad")
    drum("cape", (0, -2, 0), 8.6, 1.7, "9e795c", 7.7, 12)
    drum("cape", (0, -0.3, 0), 7.9, 0.3, "95ce79", 7.6, 12)
    for x, z, h in [(-5, -4, 3.8), (-3.9, -5.3, 2.7), (-6, -2.6, 2.4),
                    (6, 2, 3.4), (4.9, 3.3, 2.1), (1.2, -6, 2.6)]:
        drum("cape", (x, 0, z), 0.18, h / 2, "855748", sides=5)
        for level, color in enumerate(["156158", "248467", "44a576"]):
            drum("cape", (x, h*(0.2+level*0.2), z), h*(0.26-level*0.04),
                 h*0.48, color, 0.02, 6)
    for x, z, h in [(-18, -19, 5), (1, -28, 8), (17, -29, 5), (29, -26, 8),
                    (34, -9, 6), (38, 9, 8), (-21, 15, 6), (-16, 30, 7)]:
        drum("cape", (x, -2, z), h*1.6, h, "477999", 1.8, 7)
    for x, y, z in [(-9, 7, -21), (6, 6, -16), (18, 7, 2), (-12, 8, 18)]:
        box("cape", (x, y, z), (4, 0.38, 1.9), "fffbeb")
        box("cape", (x+1, y+0.52, z), (1.6, 0.34, 1.3), "fffbeb")
    drum("shadow", (0, 0, 0), 1.73, 0.01, "659761", sides=12)


def write_glb(path):
    binary = bytearray()
    views, accessors, meshes = [], [], []
    for name, vertices in models.items():
        view = len(views)
        views.append(dict(buffer=0, byteOffset=len(binary), byteLength=len(vertices)*24,
                          byteStride=24, target=34962))
        for vertex in vertices:
            binary.extend(pack("<6f", *vertex))
        attributes = {}
        for attribute, offset in [("POSITION", 0), ("COLOR_0", 12)]:
            attributes[attribute] = len(accessors)
            accessor = dict(bufferView=view, byteOffset=offset, componentType=5126,
                            count=len(vertices), type="VEC3")
            if attribute == "POSITION":
                xyz = list(zip(*vertices))[:3]
                accessor.update(min=list(map(min, xyz)), max=list(map(max, xyz)))
            accessors.append(accessor)
        meshes.append(dict(name=name, primitives=[dict(attributes=attributes)]))
    nodes = [dict(mesh=i) for i in range(len(meshes))]
    doc = dict(asset=dict(version="2.0"), buffers=[dict(byteLength=len(binary))],
               bufferViews=views, accessors=accessors, meshes=meshes, nodes=nodes,
               scene=0, scenes=[dict(nodes=list(range(len(nodes))))])
    text = json.dumps(doc, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    header = pack("<4sIII4s", b"glTF", 2, 28+len(text)+len(binary), len(text), b"JSON")
    path.write_bytes(header + text + pack("<I4s", len(binary), b"BIN\0") + binary)


if __name__ == "__main__":
    build_rover()
    build_station()
    build_landscape()
    write_glb(Path(__file__).with_name("harbor.glb"))
