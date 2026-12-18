"""Riveter with a recessed pressure scale, protected sights and an exhaust plume."""

from math import cos, sin, tau
from random import Random

from mathutils import Vector

from forms import Part, RIGHT, FRONT, UP
from riveter import TOOL, MUZZLE, fastener, glove, body, barrel, feed, impacts
from weather import color


def scale_plate(m):
    # A shallow inset behind the yoke keeps the gauge below the sight line.
    bezel = Vector((0.003, 0.094, -0.344))
    m.panel("black", bezel, (0.177, 0.053, 0.058), 0.012)
    m.panel("steel", bezel + FRONT * 0.026, (0.156, 0.048, 0.019), 0.008)
    m.panel("rubber", bezel + FRONT * 0.037, (0.127, 0.036, 0.009), 0.004)
    m.panel("glass", bezel + FRONT * 0.041, (0.113, 0.029, 0.006), 0.002)
    for i in range(17):
        height = 0.007 if i % 4 == 0 else 0.004
        p = bezel + Vector((-0.047 + i * 0.0057, 0.006, 0.045))
        m.panel("nickel", p, (0.0014, height, 0.001))
    for k in range(10):
        p = bezel + Vector((-0.046 + k * 0.01, -0.004, 0.045))
        mat = "cyan" if k < 6 else "iron"
        m.panel(mat, p, (0.007, 0.004, 0.001))
    m.panel("amber", bezel + Vector((0.012, -0.007, 0.046)), (0.002, 0.011, 0.002))
    for s in (-1, 1):
        p = bezel + RIGHT * 0.07 * s + FRONT * 0.035
        fastener(m, p, FRONT, 0.0047)
        m.panel("patina", p + UP * 0.012, (0.007, 0.001, 0.003))
    m.panel("iron", (0.0, 0.049, -0.302), (0.155, 0.056, 0.025), 0.008)
    for k in range(9):
        m.panel("black", (-0.049 + 0.012 * k, 0.056, -0.287), (0.006, 0.021, 0.005), 0.001, (0, 0, -0.32))
    m.panel("orange", (-0.078, 0.056, -0.278), (0.01, 0.048, 0.059), 0.004)


def irons():
    m = Part(TOOL, "Pressure scale • forged guard")
    base = Vector((0, 0.111, -0.453))
    m.panel("black", base, (0.162, 0.046, 0.071), 0.009)
    m.panel("iron", base + UP * 0.018, (0.159, 0.019, 0.069), 0.004)
    m.panel("steel", base + FRONT * 0.031, (0.129, 0.017, 0.024), 0.005)
    for s in (-1, 1):
        hand = RIGHT * s
        # The sight is open through the middle.
        edges = [
            base + hand * x + UP * y
            for x, y in ((0.061, 0.014), (0.061, 0.056), (0.053, 0.069), (0.044, 0.069))
        ]
        for a, b in zip(edges, edges[1:]):
            m.tube("iron", a, b, 0.012, 8)
            m.tube("black", a - FRONT * 0.018, b - FRONT * 0.018, 0.014, 8)
            m.tube("nickel", a + FRONT * 0.012, b + FRONT * 0.012, 0.0013, 5)
        m.panel("iron", base + hand * 0.068 + UP * 0.032, (0.035, 0.068, 0.054), 0.007, (0, 0, -s * 0.13))
        m.panel("cyan", base + hand * 0.067 + UP * 0.048 + FRONT * 0.03, (0.004, 0.013, 0.004))
        pivot = base + hand * 0.087
        m.tube("steel", pivot, pivot + hand * 0.024, 0.03, 12)
        m.tube("rubber", pivot + hand * 0.015, pivot + hand * 0.031, 0.026, 12)
        m.tube("brass", pivot + hand * 0.03, pivot + hand * 0.036, 0.019, 10)
        fastener(m, pivot + hand * 0.036, hand, 0.012)
        for k in range(14):
            angle = tau * k / 14
            p = pivot + (UP * cos(angle) + FRONT * sin(angle)) * 0.027
            m.tube("iron", p + hand * 0.014, p + hand * 0.032, 0.003, 5)
    scale_plate(m)
    return m


def jacket():
    m = Part(TOOL, "Heat jacket • gas manifold")
    for s in (-1, 1):
        x = s * 0.089
        m.panel("oxide", (x, 0.061, -0.601), (0.029, 0.06, 0.212), 0.009)
        for j in range(8):
            z = -0.686 + j * 0.024
            m.panel("black", (x + s * 0.015, 0.066, z), (0.004, 0.033, 0.014), 0.001, (-0.27, 0, 0))
            m.panel("brass", (x + s * 0.018, 0.064, z), (0.002, 0.027, 0.005), 0, (-0.27, 0, 0))
        m.tube("iron", (x, 0.087, -0.737), (x, 0.087, -0.431), 0.009, 8)
        m.tube("steel", (x, 0.094, -0.699), (x, 0.094, -0.522), 0.006, 8)
        for z in (-0.717, -0.654, -0.538, -0.466):
            m.tube("black", (x, 0.087, z), (x, 0.087, z + 0.012), 0.013, 8)
        m.panel("iron", (x, 0.025, -0.747), (0.028, 0.116, 0.061), 0.009)
        for h in (0.06, -0.01):
            fastener(m, Vector((x + s * 0.014, h, -0.75)), RIGHT * s, 0.008)
    for k in range(3):
        m.tube("steel", (-0.14 + 0.006 * k, 0.013, -0.471), (-0.116 + 0.008 * k, 0.027, -0.591), 0.003, 6)
    return m


def blast():
    m = Part(TOOL, "Exhaust • hot plume and flung sparks")
    rng = Random(87)
    start = MUZZLE - FRONT * 0.017
    tip = start - FRONT * 0.365
    outer = color("FF7321")
    pale = color("FFE5AF")
    for i in range(26):
        angle = i * tau / 26
        across = Vector((cos(angle), sin(angle), 0))
        a = start + across * rng.uniform(0.016, 0.039)
        b = a + across.cross(FRONT) * 0.026
        flare = a - FRONT * rng.uniform(0.08, 0.26) + across * rng.uniform(0.021, 0.076)
        end = tip + across * rng.uniform(0.02, 0.104) - FRONT * rng.uniform(0.016, 0.15)
        m.face("frost", [a, b, flare], [pale, pale, color("FFAA36")])
        m.face("frost", [b, flare, end], [pale, color("FFD16A"), outer])
    for i in range(46):
        direction = Vector((rng.uniform(-1, 0.11), rng.uniform(-0.68, 1), rng.uniform(-1.6, -0.18)))
        point = start + direction * rng.uniform(0.106, 0.38)
        m.face(
            "frost",
            [point, point + UP * rng.uniform(0.001, 0.003), point + direction * rng.uniform(0.019, 0.09)],
            [pale, pale, outer],
        )
    return m


def riveter():
    return [body(), barrel(), jacket(), irons(), feed(), glove(), blast(), *impacts()]
