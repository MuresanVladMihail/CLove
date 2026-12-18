"""Freight container, salt-stained depot and the suspended power feed."""

from math import pi, sin, cos
from random import Random

from mathutils import Vector

from forms import Part, RIGHT, FRONT, UP


def cargo(box):
    x, h, z = box["p"]
    w, _, d = box["half"]
    m = Part("yard", "Cargo • latch and shock frame")
    p = Vector((x, h, z))
    m.panel("iron", p, (2 * w - 0.1, 2 * h - 0.08, 2 * d - 0.08), 0.09)
    for across, normal, width, depth in [(RIGHT, FRONT, w, d), (-FRONT, RIGHT, d, w)]:

        def face(mat, u, v, thick, a, b, c, bevel=0.01):
            dims = (a, b, c) if normal == FRONT else (c, b, a)
            m.panel(mat, p + across * u + UP * v + normal * (depth + thick), dims, bevel)

        face("olive", 0, 0, -0.055, width * 2 - 0.25, h * 2 - 0.25, 0.089, 0.041)
        face("oxide", 0, 0.308, -0.004, 2 * width - 0.22, 0.181, 0.036)
        face("orange", 0, 0.392, 0.016, 2 * width - 0.22, 0.031, 0.011)
        face("black", 0, 0.055, -0.01, width * 2 - 0.36, 0.126, 0.046)
        for i in range(-4, 5):
            u = i * width * 0.177
            face("steel", u, -0.28, 0.001, 0.04, 0.268, 0.025)
            face("nickel", u, 0.443, 0.002, 0.024, 0.021, 0.024)
        for i in range(-1, 2):
            face("steel", i * (width - 0.19), -0.02, 0.001, 0.083, 2 * h - 0.18, 0.12)
        for sign in (-1, 1):
            face("iron", 0, sign * (h - 0.101), 0.001, 2 * width, 0.15, 0.13, 0.02)
            face("ochre", 0, sign * (h - 0.24), 0.012, 2 * width - 0.29, 0.069, 0.043)
            for xsign in (-1, 1):
                u = xsign * (width - 0.126)
                v = sign * (h - 0.116)
                face("black", u, v, 0.046, 0.258, 0.23, 0.112, 0.03)
                face("steel", u, v, 0.103, 0.112, 0.1, 0.041)
                face("nickel", u, v, 0.127, 0.039, 0.037, 0.01)
            u = sign * (width - 0.32)
            face("black", u, 0.046, 0.033, 0.183, 0.245, 0.097)
            face("nickel", u, 0.072, 0.089, 0.101, 0.092, 0.032)
            if width > 1:
                a = p + across * sign * 0.14 - UP * 0.411 + normal * (depth + 0.043)
                b = p + across * sign * 1.07 + UP * 0.34 + normal * (depth + 0.043)
                m.stripe("iron", a, b, 0.102, normal)
                m.tube("steel", a, b, 0.036, 6)
    for sign in (-1, 1):
        m.panel("black", (x + sign * (w - 0.051), h, z), (0.126, 2 * h, 2 * d + 0.04), 0.026)
        m.panel("steel", (x + sign * (w - 0.051), h, z + d + 0.048), (0.076, 2 * h - 0.31, 0.053), 0.012)
        for k in range(4):
            u = x + sign * (0.39 + k * 0.132)
            m.stripe("black", (u, 0.17, z + d + 0.04), (u + 0.048, 0.298, z + d + 0.04), 0.069)
    m.panel("black", (x + w + 0.06, h + 0.07, z), (0.054, 0.39, 0.61), 0.012)
    m.digits("07", (x + w + 0.092, h + 0.17, z + 0.165), 0.20, across=-FRONT)
    for k in range(7):
        reach = 0.118 if k % 3 else 0.187
        m.panel("nickel", (x + w + 0.027, h - 0.279 - 0.022 * k, z + 0.182), (0.011, 0.009, reach))
    for k in range(5):
        m.panel("ochre", (x + w + 0.036, h - 0.283 - 0.024 * k, z - 0.112), (0.011, 0.015, 0.082))
    for u in (-0.77, 0.77):
        m.panel("orange", (x + u, h * 2, z), (0.1, 0.067, d * 1.48), 0.019)
    return m


def wall(box):
    x, y, z = box["p"]
    a, b, d = box["half"]
    left = x - a
    front = z + d
    m = Part("yard", "07 • turbine hall")
    m.panel("iron", (x, y, z), (2 * a, 2 * b, 2 * d), 0.085)
    rng = Random(15)
    for i in range(5):
        cx = left + 1.53 + 3 * i
        m.panel("steel", (cx, 3.2, front), (2.93, 3.26, 0.14), 0.034)
        m.panel("iron", (cx, 3.73, front + 0.066), (2.69, 1.93, 0.11), 0.038)
        m.panel("olive", (cx, 3.73, front + 0.121), (2.53, 1.8, 0.051), 0.014)
        for row in range(12):
            u = cx + rng.uniform(-1.22, 1.22)
            m.panel("patina", (u, 4.52, front + 0.154), (0.016, rng.uniform(0.09, 0.4), 0.01))
        m.panel("black", (cx, 5.08, front + 0.06), (2.87, 0.62, 0.22), 0.04)
        for bay in range(5):
            mat = "lamp" if bay in (1, 2) else "glass"
            m.panel(mat, (cx - 1.11 + bay * 0.56, 5.08, front + 0.184), (0.481, 0.432, 0.045))
            m.panel("iron", (cx - 1.11 + bay * 0.56, 5.16, front + 0.22), (0.489, 0.043, 0.045))
        for sign in (-1, 1):
            pillar = cx + sign * 1.451
            m.panel("black", (pillar, 2.85, front + 0.12), (0.26, 5.66, 0.35), 0.051)
            m.panel("steel", (pillar, 2.89, front + 0.308), (0.125, 5.48, 0.058))
            m.panel("oxide", (pillar, 0.88, front + 0.31), (0.25, 1.73, 0.19))
            for h in (1.75, 2.6, 4.65, 5.47):
                m.panel("nickel", (pillar, h, front + 0.34), (0.185, 0.146, 0.069), 0.02)
    m.digits("07", (left + 0.76, 4.362, front + 0.184), 1.25)
    for i in range(7):
        m.panel("orange", (left + 0.46 + i * 0.203, 2.77, front + 0.231), (0.165, 0.042, 0.016))
    for i in range(4):
        m.panel("nickel", (left + 2.32, 2.79 + i * 0.045, front + 0.238), (0.41, 0.016, 0.024))
    for j in range(3):
        m.tube(
            "oxide",
            (left - 0.07 - j * 0.12, 0, front - 0.22),
            (left - 0.07 - j * 0.12, 5.44, front - 0.22),
            0.05,
        )
    for h in (0.28, 1.98, 3.54, 4.47, 5.33):
        m.panel("steel", (left - 0.19, h, front - 0.22), (0.47, 0.077, 0.155), 0.017)
    for h in (0.28, 1.78, 2.38, 4.76, 5.59):
        m.panel("iron", (x, h, front + 0.24), (a * 2 + 0.23, 0.165, 0.31), 0.044)
    m.panel("oxide", (x, 2.04, front + 0.051), (a * 2, 0.41, 0.26))
    m.panel("black", (x, 5.74, z), (2 * a + 0.7, 0.33, 2 * d + 0.81), 0.04)
    m.panel("steel", (x, 5.85, front + 0.48), (2 * a + 0.86, 0.16, 0.13), 0.04)
    for k in range(12):
        m.tube("iron", (left + k * 1.38, 5.9, front + 0.31), (left + k * 1.38, 6.94, front + 0.31), 0.047)
    for h in (6.4, 6.93):
        m.tube(
            "oxide" if h > 6.5 else "iron", (left, h, front + 0.31), (left + 15, h, front + 0.31), 0.046
        )
    for h in (1.12, 1.48):
        m.cable(
            "steel",
            [
                (left - 0.21, h, -15),
                (left - 0.21, h, front),
                (left, h, front + 0.42),
                (x + 6, h, front + 0.42),
            ],
            0.128,
            10,
        )
    return m


def relay():
    m = Part("yard", "Tide sensor and high voltage feed")
    base = Vector((-6, 7.6, -17))
    for sign in (-1, 1):
        foot = base + RIGHT * sign * 0.74
        head = base + RIGHT * sign * 0.18 + UP * 5.4
        m.tube("iron", foot - UP * 2, head, 0.094)
        for tier in range(6):
            a = foot.lerp(head, tier / 6)
            b = foot.lerp(head, (tier + 1) / 6)
            b.x = 2 * base.x - b.x
            m.tube("steel", a, b, 0.048, 6)
    m.tube("iron", base + UP * 4, base + UP * 7, 0.085)
    m.tube("alarm", base + UP * 7, base + UP * 7.26, 0.127)
    for height in (4.72, 5.35):
        mid = base + UP * height
        m.tube("iron", mid - RIGHT * 1.34, mid + RIGHT * 1.34, 0.073, 6)
        for sign in (-1, 1):
            a = mid + RIGHT * 1.21 * sign
            b = Vector((1.23, height + 2.32, -5.24))
            path = [a.lerp(b, k / 17) - UP * (1.4 + sign * 0.16) * sin(k * pi / 17) for k in range(18)]
            m.cable("black", path, 0.022, 5)
    corner = Vector((1.23, 5.84, -5.24))
    m.tube("iron", corner, corner + UP * 2, 0.08)
    m.tube("alarm", corner + UP * 2, corner + UP * 2.15, 0.084)
    arm = Vector((-0.41, 5.45, -4.76))
    m.tube("iron", corner, arm, 0.088)
    m.tube("steel", corner + UP * 0.66, arm, 0.046)
    m.panel("iron", arm, (0.741, 0.26, 0.4), 0.074)
    m.panel("lamp", arm - UP * 0.14 + FRONT * 0.049, (0.597, 0.097, 0.37), 0.023)
    return m
