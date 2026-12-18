"""Rainwater on the quay. Reflections follow world positions and the recorded eye."""

from math import exp
from mathutils import Vector
from foreshore import pads, beach, wrack
from weather import color, smooth

SODIUM = color("FFB553")


def tide_line(boxes):
    coast = beach(boxes)
    # A thin band of flooded sand and lamp spill around the lower latches.
    for mat, vertices, tones in coast.faces:
        for i, p in enumerate(vertices):
            salt = smooth(-5.3, -7.7, p.x)
            glow = exp(-((p.x + 1.93) ** 2 + (p.z - 5.2) ** 2) / 0.27)
            tones[i] = tones[i].lerp(Vector((0.57, 0.82, 0.97)), salt) + SODIUM * glow
    return coast


def floodlight(m):
    # Slotted amber guide lights flush with the cart rail.
    for z in (-3.82, -0.72, 2.38, 5.48, 8.58):
        m.panel("black", (-1.3, 0.039, z), (0.177, 0.035, 0.68), 0.009)
        for k in (-1, 0, 1):
            m.panel("amber", (-1.3, 0.060, z + k * 0.172), (0.065, 0.013, 0.105), 0.002)


def wet_deck(boxes):
    apron = pads()
    for mat, verts, tones in apron.faces:
        if mat == "scree":
            for i, p in enumerate(verts):
                tones[i] *= Vector((0.66, 0.81, 0.94))
                tones[i] += SODIUM * (0.45 * exp(-((p.x + 1.1) ** 2 + (p.z - 5.49) ** 2)))
    floodlight(apron)
    return [tide_line(boxes), apron, *wrack()]
