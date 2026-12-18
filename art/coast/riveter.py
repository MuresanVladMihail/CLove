"""Pneumatic Riveter. The tool origin is the shoulder socket, muzzle along -Z."""

from math import cos, sin, tau
from random import Random

from mathutils import Vector

from forms import Part, RIGHT, FRONT, UP
from weather import color

TOOL = "riveter_fire"
CENTER = UP * 0.013
MUZZLE = CENTER - FRONT * 0.946
MOUTH = 0.041


def barrel():
    m = Part(TOOL, "Ram • sleeve and return vents")
    collars = [
        ("black", 0.588, 0.952, 0.043),
        ("steel", 0.728, 0.769, 0.065),
        ("black", 0.768, 0.858, 0.057),
        ("nickel", 0.86, 0.911, 0.047),
        ("iron", 0.903, 0.939, 0.055),
        ("orange", 0.928, 0.95, 0.056),
    ]
    for mat, start, end, r in collars:
        m.tube(mat, CENTER - FRONT * start, CENTER - FRONT * end, r, 12)
    for i in range(5):
        a = CENTER - FRONT * (0.768 + i * 0.017)
        m.tube("iron", a, a - FRONT * 0.01, 0.062, 12)
    m.panel("steel", (0, 0.071, -0.806), (0.087, 0.054, 0.04), 0.008)
    for s in (-1, 1):
        m.panel("black", (s * 0.024, 0.106, -0.806), (0.011, 0.046, 0.039), 0.004, (0, 0, 0.24 * s))
    m.panel("amber", (0, 0.103, -0.8), (0.007, 0.032, 0.01))
    return m


def fastener(m, center, normal, r):
    m.tube("iron", center, center + normal * 0.002, r, 10)
    m.tube("nickel", center + normal * 0.002, center + normal * 0.003, r * 0.72, 6)
    m.tube("black", center + normal * 0.003, center + normal * 0.004, r * 0.35, 6)


def body():
    m = Part(TOOL, "Housing • enamel and exposed rail")
    m.panel("black", (0, -0.021, -0.492), (0.154, 0.172, 0.51), 0.031)
    m.panel("iron", (0, 0.037, -0.536), (0.161, 0.121, 0.46), 0.026)
    m.panel("orange", (0, 0.037, -0.582), (0.173, 0.118, 0.322), 0.022)
    m.panel("black", (0, 0.042, -0.697), (0.18, 0.127, 0.067), 0.013)
    m.panel("steel", (0, 0.017, -0.417), (0.191, 0.17, 0.059), 0.017)
    m.panel("black", (0, 0.014, -0.362), (0.192, 0.171, 0.104), 0.021)
    m.panel("iron", (0, 0.015, -0.322), (0.188, 0.163, 0.087), 0.018)
    m.panel("steel", (0, -0.046, -0.517), (0.164, 0.04, 0.281), 0.009)
    for s in (-1, 1):
        m.panel("black", (0.086 * s, 0.044, -0.579), (0.014, 0.059, 0.142), 0.005)
        for k in range(6):
            m.panel(
                "steel",
                (0.094 * s, 0.044, -0.638 + k * 0.022),
                (0.009, 0.051, 0.011),
                0.002,
                (0.28, 0, 0),
            )
        m.panel("oxide", (0.081 * s, 0.014, -0.496), (0.024, 0.068, 0.084), 0.009)
        for k in range(3):
            u = -0.456 - k * 0.021
            m.stripe("chalk", (0.0935 * s, -0.002, u), (0.0935 * s, 0.038, u - 0.019), 0.009, RIGHT * s)
        for z in (-0.717, -0.673, -0.49, -0.408, -0.345):
            fastener(m, Vector((s * 0.097, 0.032, z)), RIGHT * s, 0.007)
    m.panel("black", (0, 0.093, -0.57), (0.098, 0.027, 0.338), 0.007)
    for k in range(14):
        z = -0.719 + 0.021 * k
        m.panel("iron", (0, 0.109, z), (0.088, 0.012, 0.013), 0.002)
        m.panel("steel", (0, 0.113, z + 0.006), (0.069, 0.003, 0.002))
    m.panel("steel", (-0.049, 0.096, -0.594), (0.009, 0.008, 0.308), 0.002)
    m.panel("nickel", (-0.058, 0.09, -0.554), (0.003, 0.005, 0.156))
    return m


def feed():
    m = Part(TOOL, "Regulator • pressure vessel")
    axis = Vector((-0.109, -0.003, 0))
    for mat, start, end, r in (
        ("black", 0.28, 0.558, 0.029),
        ("iron", 0.339, 0.531, 0.036),
        ("oxide", 0.367, 0.504, 0.037),
        ("nickel", 0.45, 0.466, 0.039),
        ("black", 0.315, 0.36, 0.038),
        ("steel", 0.337, 0.349, 0.039),
        ("black", 0.501, 0.549, 0.039),
        ("nickel", 0.516, 0.532, 0.04),
    ):
        m.tube(mat, axis - FRONT * start, axis - FRONT * end, r, 12)
    for i in range(4):
        m.panel("ochre", (-0.139, 0.014, -0.37 - i * 0.015), (0.005, 0.007, 0.008))
    path = [
        (-0.115, 0.009, -0.534),
        (-0.118, 0.013, -0.608),
        (-0.113, 0.026, -0.661),
        (-0.083, 0.022, -0.709),
    ]
    m.cable("black", path, 0.011, 8)
    m.cable("orange", [(x, y + 0.009, z) for x, y, z in path], 0.004, 6)
    return m


def sight():
    m = Part(TOOL, "Open sight • tritium inserts")
    m.panel("steel", (0, 0.108, -0.406), (0.158, 0.033, 0.091), 0.007)
    m.panel("black", (0, 0.13, -0.407), (0.129, 0.035, 0.067), 0.006)
    for s in (-1, 1):
        m.panel("iron", (s * 0.055, 0.154, -0.408), (0.021, 0.065, 0.044), 0.006, (0, 0, -s * 0.145))
        m.panel("nickel", (s * 0.058, 0.178, -0.408), (0.021, 0.003, 0.034))
        m.panel("cyan", (s * 0.056, 0.164, -0.385), (0.008, 0.011, 0.002))
        m.panel("black", (s * 0.092, 0.105, -0.409), (0.031, 0.052, 0.059), 0.009)
        m.tube("steel", (s * 0.091, 0.109, -0.409), (s * 0.118, 0.109, -0.409), 0.024, 12)
        fastener(m, Vector((s * 0.118, 0.109, -0.409)), RIGHT * s, 0.014)
    m.panel("iron", (0, 0.116, -0.357), (0.156, 0.051, 0.041), 0.008)
    m.panel("black", (0, 0.116, -0.336), (0.114, 0.029, 0.009), 0.004)
    for x in (-0.041, -0.021, -0.001, 0.019, 0.039):
        m.panel("cyan", (x, 0.116, -0.33), (0.013, 0.007, 0.004), 0.001)
    for s in (-1, 1):
        fastener(m, Vector((s * 0.066, 0.116, -0.336)), FRONT, 0.006)
        fastener(m, Vector((s * 0.071, 0.058, -0.278)), FRONT, 0.007)
        m.panel("steel", (s * 0.061, 0.099, -0.331), (0.009, 0.004, 0.064))
    m.panel("ochre", (0, 0.101, -0.314), (0.093, 0.004, 0.012))
    for i in range(-3, 4):
        m.panel("black", (0.013 * i, 0.104, -0.314), (0.006, 0.002, 0.012), 0, (0, 0.36, 0))
    m.panel("black", (0, 0.029, -0.276), (0.144, 0.111, 0.038), 0.01, (0.19, 0, 0))
    m.panel("glass", (0, 0.036, -0.254), (0.114, 0.064, 0.007), 0.002, (0.19, 0, 0))
    for i in range(5):
        m.panel("cyan", (-0.041 + i * 0.02, 0.043, -0.247), (0.012, 0.009, 0.003))
    for x in (-0.054, 0.054):
        fastener(m, Vector((x, 0.074, -0.25)), FRONT, 0.0047)
    return m


def glove():
    m = Part(TOOL, "Support hand • thermal gauntlet")
    wrist = Vector((-0.122, -0.153, -0.538))
    elbow = Vector((-0.231, -0.255, -0.258))
    for mat, start, end, r in (
        ("iron", 0, 1, 0.081),
        ("olive", 0.33, 0.98, 0.088),
        ("black", 0.22, 0.39, 0.093),
        ("orange", 0.287, 0.346, 0.095),
        ("rubber", 0.035, 0.25, 0.079),
    ):
        m.tube(mat, wrist.lerp(elbow, start), wrist.lerp(elbow, end), r, 10)
    m.panel("black", (-0.084, -0.093, -0.621), (0.135, 0.115, 0.192), 0.036, (0.15, -0.12, -0.28))
    for i in range(4):
        offset = Vector((-0.118 - 0.003 * i, -0.064 + 0.008 * i, -0.702 + 0.032 * i))
        m.panel("rubber", offset, (0.058, 0.092, 0.032), 0.012, (0, 0.15, -0.24))
        m.panel("iron", offset - RIGHT * 0.025, (0.021, 0.041, 0.028), 0.008, (0, 0.15, -0.24))
    m.panel("rubber", (-0.131, -0.029, -0.606), (0.067, 0.07, 0.131), 0.028, (-0.54, 0.21, 0))
    m.panel("olive", (-0.151, -0.022, -0.604), (0.032, 0.036, 0.074), 0.011, (-0.54, 0.21, 0))
    return m


def flare(m, source, radius, seed):
    rng = Random(seed)
    orange, cream = color("FA7024"), color("FFF8C7")
    for i in range(11):
        angle = tau * i / 11
        direction = Vector((cos(angle), sin(angle), -0.22))
        width = direction.cross(FRONT) * radius * rng.uniform(0.12, 0.58)
        start = source + direction * radius * 0.14
        tip = source + direction * radius * rng.uniform(0.65, 3.35)
        m.face("frost", [start - width, tip, start + width], [cream, orange, cream])
        for j in range(2):
            end = source + direction * rng.uniform(3.8, 6) * radius
            p = end - direction * radius * rng.uniform(0.16, 0.88)
            m.face("frost", [p - width * 0.14, end, p + width * 0.14], [orange, cream, orange])
    m.tube("lamp", source, source - FRONT * radius * 3, radius, 8, radius * 0.32)


def riveter():
    m = Part(TOOL, "Expanding muzzle gases")
    flare(m, MUZZLE - FRONT * 0.151, MOUTH * 1.27, 213)
    return [body(), barrel(), sight(), feed(), glove(), m]


def impacts():
    parts = []
    for name in ("spark", "splash", "dust"):
        effect = Part(name, name)
        flare(effect, Vector((0, 0, 0)), 0.046, 11)
        parts.append(effect)
    for name in ("bolt", "nail"):
        rod = Part(name, name)
        rod.tube("lamp", (0, 0, 0.24), (0, 0, -0.24), 0.012, 6)
        parts.append(rod)
    mark = Part("mark", "Fastener head")
    mark.panel("black", (0, 0, 0), (0.05, 0.05, 0.05), 0.015)
    return parts + [mark]
