"""Cladding and service equipment sized to the island's authored collision boxes."""

from math import exp
from random import Random

from forms import Part
from storm.dock import gantry
from weather import color


def shell(walls):
    m = Part("station", "07 • hangar shell")
    for wall in walls:
        name = wall["name"]
        if name.startswith(("Bluff", "Tower", "Rack")) or name.endswith("limit") or name == "Ground":
            continue
        x, y, z = wall["position"]
        dx, dy, dz = wall["props"]["half_extents"]
        m.panel("iron", (x, y, z), (2 * dx, 2 * dy, 2 * dz), 0.035)
        if "column" in name or "jamb" in name:
            m.panel("oxide", (x, 0.68, z), (2 * dx + 0.052, 0.672, 2 * dz + 0.031))
            m.panel("steel", (x, y, z + dz), (0.188, dy * 1.76, 0.065))
            m.panel("lamp", (x, y * 1.62, z + dz + 0.04), (0.11, 0.228, 0.036))
    for z in (-14.6, -11, -7.4):
        m.panel("black", (1.3, 2, z), (0.637, 2.4, 0.15))
    for height in (1.01, 3.24):
        m.panel("steel", (1.3, height, -11), (0.779, 0.096, 7.6), 0.024)
    for k in range(4):
        z = -13.92 + k * 1.89
        m.panel("olive", (0.978, 4.217, z), (0.104, 1.601, 1.807), 0.044)
        m.panel("oxide", (0.881, 3.578, z), (0.102, 0.18, 1.794))
    return m


def portico():
    m = Part("station", "07 • bay guides and storm gate")
    rng = Random(72)
    for x, w in [(3, 3.72), (13, 5.63)]:
        m.panel("black", (x, 2.78, -4.607), (w, 4.106, 0.151), 0.067)
        m.panel("olive", (x, 2.87, -4.505), (w - 0.24, 3.445, 0.1), 0.044)
        m.panel("oxide", (x, 1.479, -4.438), (w - 0.26, 0.376, 0.064))
        for k in range(18):
            length = rng.uniform(0.09, 0.68)
            m.panel(
                "patina",
                (x + rng.uniform(-w * 0.41, w * 0.41), 4.49 - length * 0.5, -4.442),
                (0.019, length, 0.014),
            )
        m.panel("black", (x, 5.06, -4.6), (w, 0.63, 0.286), 0.027)
        for k in range(7):
            pane = "glass" if k in (0, 3, 6) else "lamp"
            m.panel(pane, (x + w * (k - 3) / 7.6, 5.078, -4.449), (w / 8.38, 0.421, 0.036))
    m.digits("07", (11.68, 4.107, -4.379), 1.984)
    for k in range(11):
        m.panel("iron", (3.04, 2.2 + k * 0.143, -4.365), (1.796, 0.075, 0.183))
    for x in (4.726, 10.27):
        m.panel("iron", (x, 2.288, -4.274), (0.268, 4.588, 0.298), 0.038)
        m.panel("amber", (x, 2.92, -4.093), (0.084, 1.116, 0.079))
        for k in range(6):
            m.stripe(
                "lamp",
                (x - 0.126, 0.31 + k * 0.242, -4.117),
                (x + 0.126, 0.443 + k * 0.242, -4.117),
                0.09,
            )
    m.panel("black", (7.5, 4.053, -3.902), (5.21, 0.621, 0.41), 0.058)
    m.panel("oxide", (7.5, 4.34, -3.818), (5.473, 0.151, 0.621), 0.03)
    for k in range(5):
        m.panel("lamp", (5.824 + k * 0.837, 3.946, -3.673), (0.746, 0.071, 0.055))
    for x in (5.55, 9.45):
        for i in range(11):
            m.panel("ochre", (x, 0.024, -3.27 + i * 0.85), (0.107, 0.021, 0.504))
    return m


def power_room(walls):
    m = Part("station", "Power hall • rectifiers and conduits")
    for rack in walls:
        if not rack["name"].startswith("Rack"):
            continue
        x, y, z = rack["position"]
        m.panel("black", (x, y, z), (1.8, 3.4, 0.92), 0.08)
        for k in range(5):
            cy = 0.42 + k * 0.618
            m.panel("iron", (x, cy, -15.71), (1.622, 0.55, 0.124), 0.035)
            m.panel("cyan" if k % 3 else "amber", (x - 0.47, cy, -15.632), (0.361, 0.041, 0.032))
            for j in range(5):
                m.panel("black", (x + 0.144 + j * 0.121, cy, -15.621), (0.053, 0.277, 0.051))
        m.cable(
            "oxide", [(x, 3.33, -16.135), (x, 4.205, -16.135), (x, 4.535, -15.52), (x, 4.535, -14)], 0.088
        )
    for z in (-14, -10, -6):
        m.panel("steel", (8.5, 4.96, z), (14.23, 0.717, 0.638), 0.072)
        for x in (3.3, 8.5, 13.7):
            m.panel("black", (x, 4.561, z), (2.81, 0.255, 0.664), 0.033)
            for s in (-1, 1):
                m.panel("lamp" if x == 8.5 else "cyan", (x, 4.412, z + s * 0.132), (2.57, 0.055, 0.091))
        for side in (-1, 1):
            m.cable(
                "rubber",
                [(8.5 + side * 0.9, 4.86, z), (8.5 + side * 2.39, 4.04, z), (8.5 + side * 3.93, 4.86, z)],
                0.034,
            )
    for x in (2.12, 2.43, 14.61):
        m.tube("oxide", (x, 4.35, -16.431), (x, 4.35, -5.22), 0.111, 8)
    for i in range(9):
        z = -16.14 + i * 1.309
        for j in range(11):
            x = 2.03 + j * 1.278
            base = color("445966").lerp(color("849DA1"), 0.56 * exp(-((x - 8.5) ** 2) / 3))
            vertices = [
                (x + u, 0.035, z + v)
                for u, v in ((-0.63, -0.642), (0.63, -0.642), (0.63, 0.642), (-0.63, 0.642))
            ]
            tones = [
                base.lerp(color("E2B784"), 0.36 * exp(-((w + 9.85) ** 2) / 7 - ((a - 5.31) ** 2) / 0.22))
                for a, y, w in vertices
            ]
            m.face("frost", vertices, tones)
        for x in (5.05, 9.95):
            m.panel("amber" if i % 3 == 0 else "ochre", (x, 0.046, z), (0.056, 0.013, 1.193))
    return m


def roof():
    m = Part("station", "Observation deck • abandoned shift")
    m.panel("black", (9.8, 7.318, -10.65), (8.35, 2.887, 6.45), 0.144)
    for k in range(8):
        x = 6.294 + k * 1.001
        m.panel(
            "glass" if k not in (2, 3, 6) else "lamp", (x, 7.78, -7.413), (0.887, 1.128, 0.134), 0.031
        )
        m.panel("iron", (x, 7.984, -7.32), (0.964, 0.075, 0.067))
        m.panel("olive", (x, 6.53, -7.351), (0.944, 1.062, 0.251), 0.045)
    m.panel("steel", (9.8, 8.774, -10.588), (8.78, 0.347, 6.79), 0.057)
    m.panel("oxide", (9.8, 8.606, -7.14), (8.52, 0.113, 0.238))
    for x, z, h in [(6.6, -10, 3.71), (7.5, -9, 2.15), (13.5, -8, 4.51)]:
        m.tube("iron", (x, 8.82, z), (x, 8.82 + h, z), 0.083, 7, 0.051)
        m.tube("alarm", (x, 8.81 + h, z), (x, 8.96 + h, z), 0.089, 7)
        m.panel("steel", (x, 8.57 + h * 0.75, z), (1.381, 0.09, 0.118))
    for i in range(12):
        m.tube("iron", (1 + i * 1.35, 5.83, -5.1), (1 + i * 1.35, 6.796, -5.1), 0.034, 6)
    for y in (6.28, 6.798):
        m.tube("oxide" if y > 6.5 else "iron", (1, y, -5.1), (16, y, -5.1), 0.031, 6)
    for i in range(16):
        m.panel("patina", (1.08 + i, 5.897, -6.041), (0.025, 0.01, 2.77))
    m.panel("steel", (5.08, 6.592, -5.88), (1.284, 0.116, 0.893), 0.033)
    for x in (4.6, 5.56):
        m.panel("iron", (x, 6.229, -5.88), (0.102, 0.65, 0.748))
    m.tube("enamel", (5.13, 6.65, -5.82), (5.13, 6.911, -5.82), 0.114, 10)
    m.tube("black", (5.13, 6.912, -5.82), (5.13, 6.918, -5.82), 0.1, 10)
    m.cable(
        "nickel",
        [(5.21, 6.716, -5.82), (5.31, 6.716, -5.82), (5.31, 6.877, -5.82), (5.21, 6.877, -5.82)],
        0.018,
    )
    return m


def tower():
    m = Part("station", "Relay mast")
    for x in (-4.3, 4.5):
        for z in (-22, -28):
            m.panel("iron", (x, 0.48, z), (0.32, 0.96, 0.32), 0.041)
            m.panel("amber", (x, 0.876, z), (0.35, 0.156, 0.35))
    m.tube("iron", (-1, 0.02, -32), (-1, 4.03, -32), 2.02, 10, 1.34)
    for k in range(8):
        y = 4 + k * 1.45
        m.tube("steel", (-1, y, -32), (-1, y + 1.47, -32), 0.357, 8, 0.273)
        m.tube("oxide", (-1, y, -32), (-1, y + 0.24, -32), 0.421, 8)
        m.panel("iron", (-1, y + 0.391, -32), (2.891, 0.136, 0.236))
    for s in (-1, 1):
        m.tube("black", (-1, 12, -32), (-1 + 6 * s, 0, -36), 0.033, 5)
    m.tube("alarm", (-1, 15.59, -32), (-1, 16, -32), 0.14)
    return m


def station(walls):
    arm = gantry()
    arm.model = "station"
    return [shell(walls), portico(), power_room(walls), arm, roof(), tower()]
