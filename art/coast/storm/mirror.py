"""Bake rainwater reflections from the recorded CLove transforms in Blender."""

from math import exp

from mathutils import Matrix, Vector, noise
from mathutils.bvhtree import BVHTree

from forms import Part
from weather import color, smooth, basis

WATER_Y = 0.019
STEP = 0.077
IRON = color("364554")
OIL = color("253541")
HIGHLIGHT = color("AACBDB")
LAMP = color("FFAE4C")
BOUNCE = {
    "lamp": LAMP,
    "amber": LAMP,
    "alarm": color("FF542A"),
    "signal": color("FF4621"),
    "nickel": color("738693"),
    "ochre": color("B47339"),
    "chalk": color("BBBCB0"),
    "rubber": color("1D2933"),
    "enamel": color("848378"),
    "black": color("172532"),
}


def actor_matrices(draws):
    for name, x, y, z, yaw, pitch, size, layer in draws:
        if name.startswith("porter_"):
            yield (
                Matrix.Translation((x, y, z))
                @ Matrix.Rotation(-yaw, 4, "Y")
                @ Matrix.Rotation(pitch, 4, "X")
                @ Matrix.Scale(size, 4)
            )


def mirrors(parts, frame):
    vertices, faces, albedo = [], [], []

    def add(part, transform):
        for mat, points, tints in part.faces:
            if tints and mat == "frost" or max(p.y for p in points) < -1:
                continue
            index = len(vertices)
            vertices.extend(transform @ v for v in points)
            faces.append(list(range(index, index + len(points))))
            albedo.append(BOUNCE.get(mat, IRON))

    for part in parts:
        if part.model == "porter":
            for transform in actor_matrices(frame["draws"]):
                add(part, transform)
        if part.model in ("yard", "station") and part.name.startswith(
            ("07", "Gantry", "Cargo", "Tide sensor")
        ):
            add(part, Matrix.Identity(4))
    return BVHTree.FromPolygons(vertices, faces), albedo


def reflected(p, eye, right, tree, albedo, drift):
    ray = p - eye
    ray.y = -ray.y
    ray.normalize()
    ray += right * (drift * 0.019)
    ray.y += 0.012 * drift
    hit, n, face, dist = tree.ray_cast(p, ray, 27)
    if hit is not None:
        return albedo[face] * (0.68 + 0.54 * abs(n.y))
    clouds = noise.noise(ray * 8) * 0.45 + 0.56
    return color("485771").lerp(HIGHLIGHT, clouds)


def water_vertex(x, z, eye, right, tree, albedo):
    p = Vector((x, WATER_Y, z))
    height = noise.noise(Vector((x * 1.52, z * 1.47, 8)))
    wind = noise.noise(Vector((x * 11, z * 16, 13)))
    water = smooth(-0.23, 0.38, height + wind * 0.22)
    wet = reflected(p, eye, right, tree, albedo, wind)
    tint = OIL.lerp(wet, water * 0.76 + 0.08)
    # Vertical streak from the amber rail light in the viewer's line of sight.
    beam = abs((x + 1.3) * 0.661 - (z - 5.48) + wind * 0.083)
    falloff = exp(-(((x + 0.73) / 1.69) ** 2))
    tint += LAMP * (0.86 * falloff * exp(-beam * beam / 0.022) * (0.52 + water * 0.92))
    return p, tint, height


def runoff(parts, frame):
    eye, _, right = basis(frame["camera"])
    tree, albedo = mirrors(parts, frame)
    m = Part("yard", "Wet slip • reflected cargo and power house")
    last = []
    for j in range(157):
        z = -4.5 + j * STEP
        row = []
        for i in range(60):
            x = -1.129 + i * STEP
            row.append(water_vertex(x, z, eye, right, tree, albedo))
            if not (i and j):
                continue
            ring = [last[i - 1], row[i - 1], row[i], last[i]]
            if sum(v[2] for v in ring) < -0.92 or (z > 6 and x > 1.86):
                continue
            # Leave expansion joints clear at the edges of the apron panels.
            if (x + 1.17) % 1.16 < 0.061 or (z + 5.36) % 1.55 < 0.053:
                continue
            m.face("frost", [v[0] for v in ring], [v[1] for v in ring])
        last = row
    return m
