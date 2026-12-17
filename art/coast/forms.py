"""Blender construction primitives. Coordinates are CLove metres, Y up."""

from math import cos, sin, tau
from random import Random

import bmesh
from mathutils import Euler, Vector

UP = Vector((0, 1, 0))
FRONT = Vector((0, 0, 1))
RIGHT = Vector((1, 0, 0))


class Part:
    """One named, editable component of a CLove mesh."""

    def __init__(self, model, name):
        self.model = model
        self.name = name
        self.faces = []

    def face(self, material, points, colors=None):
        self.faces.append((material, list(map(Vector, points)), colors))

    def panel(self, mat, center, size, bevel=0, rotation=(0, 0, 0)):
        bm = bmesh.new()
        bmesh.ops.create_cube(bm, size=1)
        for vert in bm.verts:
            vert.co = Vector(vert.co[i] * size[i] for i in range(3))
        if bevel:
            bmesh.ops.bevel(
                bm, geom=list(bm.edges), offset=min(bevel, min(size) * 0.45), segments=1, affect="EDGES"
            )
        turn = Euler(rotation).to_matrix()
        for f in bm.faces:
            self.face(mat, [turn @ v.co + Vector(center) for v in f.verts])
        bm.free()

    def tube(self, mat, start, end, radius, sides=10, tip=None):
        axis = Vector(end) - Vector(start)
        x = axis.orthogonal().normalized()
        y = axis.normalized().cross(x)
        ring = [x * cos(i * tau / sides) + y * sin(i * tau / sides) for i in range(sides)]
        a = [Vector(start) + v * radius for v in ring]
        b = [Vector(end) + v * (radius if tip is None else tip) for v in ring]
        self.face(mat, a[::-1])
        self.face(mat, b)
        for i in range(sides):
            self.face(mat, [a[i - 1], a[i], b[i], b[i - 1]])

    def cable(self, mat, path, radius, sides=6):
        for a, b in zip(path, path[1:]):
            self.tube(mat, a, b, radius, sides)

    def stripe(self, mat, start, end, width, normal=FRONT):
        a, b = Vector(start), Vector(end)
        v = normal.cross(b - a).normalized() * (width / 2)
        self.face(mat, [a - v, b - v, b + v, a + v])

    def scuff(self, seed, scale):
        """Chip exposed edges, concentrating wear on enamel and painted steel."""
        rng = Random(seed)
        paint = {"orange", "ochre", "olive", "oxide", "steel", "iron"}
        for mat, points, _ in self.faces.copy():
            if mat not in paint or len(points) < 4 or rng.random() > 0.39:
                continue
            center = sum(points, Vector()) / len(points)
            origin, end = max(
                zip(points, points[1:] + points[:1]), key=lambda pair: (pair[0] - pair[1]).length
            )
            axis = end - origin
            edge = axis.length
            if edge < scale * 0.42:
                continue
            normal = axis.cross(center - origin).normalized()
            tangent = axis.normalized()
            across = normal.cross(tangent)
            for _ in range(rng.randint(1, 4)):
                start = origin.lerp(end, rng.uniform(0.14, 0.73))
                width = rng.uniform(0.008, 0.025) * scale
                scratch = start + normal * (0.002 * scale) + across * width
                tip = scratch + tangent * min(edge * 0.165, scale * rng.uniform(0.025, 0.18))
                exposed = rng.choice(("nickel", "patina", "black"))
                self.face(exposed, [scratch, tip, scratch + across * width])

    def digits(self, number, origin, height, mat="chalk", across=RIGHT):
        """Cut stencil strokes on the sides of equipment. Origin is upper left."""
        glyphs = {
            "0": "abcedf",
            "7": "abc",
            "1": "bc",
            "3": "abgcd",
            "2": "abged",
            "4": "fgbc",
            "5": "afgcd",
            "6": "afgecd",
            "8": "abcdefg",
            "9": "abfgcd",
        }
        segments = {
            "a": (0, 0, 1, 0),
            "b": (1, 0, 1, 1),
            "c": (1, 1, 1, 2),
            "d": (0, 2, 1, 2),
            "e": (0, 1, 0, 2),
            "f": (0, 0, 0, 1),
            "g": (0, 1, 1, 1),
        }
        for i, digit in enumerate(number):
            corner = Vector(origin) + across * height * i * 0.75
            for key in glyphs[digit]:
                x, y, u, v = segments[key]
                a = corner + (across * x - UP * y) * height * 0.5
                b = corner + (across * u - UP * v) * height * 0.5
                margin = (b - a) * 0.024
                self.stripe(mat, a + margin, b - margin, height * 0.113, across.cross(UP))
