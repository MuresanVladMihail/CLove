"""Cull off-screen, static yard triangles in the single-angle GLB only."""

from math import cos, sin
from mathutils import Vector

from forms import UP
from weather import basis
from workspace import VERTICAL_FOCAL_SCALE


def trim_yard(batches, frame):
    # The yard is baked in world coordinates. Moving actors keep their full meshes.
    [yard] = [row for row in frame["draws"] if row[0] == "yard"]
    if yard[1:7] != [0, 0, 0, 0, 0, 1]:
        raise ValueError("Expected the yard at the world origin")
    eye, horizontal, right = basis(frame["camera"])
    pitch = frame["camera"][4]
    forward = horizontal * cos(pitch) + UP * sin(pitch)
    up = right.cross(forward)
    vertical = up * VERTICAL_FOCAL_SCALE
    lateral = right * (VERTICAL_FOCAL_SCALE * 9 / 16)
    # A small guard band covers rounding and edge samples at the recorded aspect ratio.
    planes = [forward * 1.02 + axis for axis in (lateral, -lateral, vertical, -vertical)]

    def outside_mask(vertex):
        delta = Vector(vertex[:3]) - eye
        return sum(1 << i for i, plane in enumerate(planes) if plane.dot(delta) < 0)

    yard_batches = batches["yard"]
    for key, vertices in list(yard_batches.items()):
        visible = []
        for i in range(0, len(vertices), 3):
            triangle = vertices[i : i + 3]
            a, b, c = map(outside_mask, triangle)
            # Reject only when all corners lie outside the same plane.
            if not (a & b & c):
                visible.extend(triangle)
        if visible:
            yard_batches[key] = visible
        else:
            del yard_batches[key]
