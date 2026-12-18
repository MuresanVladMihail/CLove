"""A braced dock loader with a shielded line scanner in its load-bearing frame."""

from math import cos, sin, tau

from mathutils import Vector

from forms import Part, RIGHT, FRONT, UP
from porter import RIG, strut, piston, shadow


def cowl(m, mat, profiles):
    """Loft the eight bevels of the armor across horizontal sections."""
    last = []
    for y, width, rear, front, corner in profiles:
        ring = [
            (x, y, z)
            for x, z in (
                (-width + corner, rear),
                (width - corner, rear),
                (width, rear + corner),
                (width, front - corner),
                (width - corner, front),
                (-width + corner, front),
                (-width, front - corner),
                (-width, rear + corner),
            )
        ]
        if not last:
            m.face(mat, ring)
        else:
            for i in range(len(ring)):
                m.face(mat, [last[i - 1], ring[i - 1], ring[i], last[i]])
        last = ring
    m.face(mat, last[::-1])


def carriage():
    m = Part(RIG, "Hoist • chest carriage")
    m.panel("black", (0, -0.139, 0), (0.594, 0.239, 0.416), 0.072)
    m.panel("iron", (0, 0.302, -0.23), (0.682, 1.04, 0.358), 0.095)
    cowl(
        m,
        "iron",
        [
            (-0.086, 0.263, -0.246, 0.204, 0.085),
            (0.153, 0.342, -0.26, 0.339, 0.09),
            (0.47, 0.386, -0.32, 0.366, 0.12),
            (0.75, 0.314, -0.34, 0.194, 0.073),
        ],
    )
    m.tube("rubber", (-0.603, 0.453, 0), (0.603, 0.453, 0), 0.159, 12)
    for s in (-1, 1):
        m.panel("steel", (s * 0.249, 0.135, 0.238), (0.124, 0.391, 0.174), 0.039, (0.19, 0, -s * 0.245))
        piston(m, (s * 0.185, -0.184, 0.143), (s * 0.325, 0.396, 0.226), 0.038)
        m.cable(
            "rubber",
            [
                (s * x, y, z)
                for x, y, z in (
                    (0.287, 0.507, 0.349),
                    (0.347, 0.36, 0.404),
                    (0.29, 0.094, 0.418),
                    (0.206, -0.11, 0.298),
                    (0.165, -0.188, 0.192),
                )
            ],
            0.027,
            8,
        )
        m.cable(
            "patina",
            [
                (s * x, y, z)
                for x, y, z in (
                    (0.294, 0.405, 0.343),
                    (0.301, 0.26, 0.417),
                    (0.219, 0.041, 0.405),
                    (0.131, -0.136, 0.193),
                )
            ],
            0.014,
        )
        m.panel("enamel", (s * 0.175, -0.124, 0.225), (0.155, 0.113, 0.103), 0.017)
        m.panel("rubber", (s * 0.178, -0.125, 0.281), (0.089, 0.035, 0.01))
    m.panel("black", (0, 0.142, 0.333), (0.38, 0.275, 0.14), 0.044)
    for i in range(7):
        m.panel("steel", (0, 0.052 + i * 0.032, 0.405), (0.296, 0.014, 0.043), 0.003, (-0.3, 0, 0))
    return m


def optics():
    m = Part(RIG, "Survey head • sealed laser aperture")
    cowl(
        m,
        "black",
        [
            (0.26, 0.273, 0.147, 0.396, 0.055),
            (0.442, 0.318, 0.1, 0.497, 0.089),
            (0.627, 0.309, 0.107, 0.465, 0.083),
            (0.772, 0.244, 0.092, 0.342, 0.071),
        ],
    )
    # The slit is recessed into a continuous glass band below the brow.
    m.panel("rubber", (0, 0.55, 0.473), (0.52, 0.173, 0.089), 0.036, (-0.149, 0, 0))
    m.panel("glass", (0, 0.553, 0.516), (0.469, 0.102, 0.018), 0.008)
    for s in (-1, 1):
        a, b = Vector((0, 0.533, 0.532)), Vector((s * 0.211, 0.568, 0.532))
        m.stripe("signal", a - UP * 0.008, b - UP * 0.002, 0.033)
        m.stripe("lamp", a, b, 0.009)
        m.stripe("lamp", a, a.lerp(b, 0.35), 0.009)
        m.panel(
            "steel", (s * 0.244, 0.534, 0.474), (0.046, 0.189, 0.164), 0.019, (-0.17, 0.23 * s, -0.17 * s)
        )
        for y in (0.478, 0.588):
            p = Vector((s * 0.247, y, 0.556))
            m.tube("nickel", p, p + FRONT * 0.016, 0.013, 6)
    cowl(
        m,
        "enamel",
        [
            (0.628, 0.33, -0.011, 0.559, 0.092),
            (0.688, 0.313, -0.05, 0.566, 0.104),
            (0.821, 0.212, -0.172, 0.276, 0.076),
            (0.852, 0.162, -0.093, 0.218, 0.048),
        ],
    )
    m.panel("black", (0, 0.631, 0.523), (0.462, 0.036, 0.105), 0.012)
    m.panel("nickel", (0, 0.68, 0.564), (0.392, 0.012, 0.013))
    m.panel("oxide", (-0.147, 0.751, 0.432), (0.066, 0.029, 0.298), 0.006, (0.432, 0, 0))
    for k in range(3):
        m.panel(
            "iron",
            (0.107, 0.728 + k * 0.029, 0.491 - k * 0.062),
            (0.13, 0.027, 0.039),
            0.006,
            (0.43, 0, 0),
        )
    cowl(
        m,
        "steel",
        [
            (0.272, 0.167, 0.278, 0.456, 0.034),
            (0.36, 0.24, 0.266, 0.527, 0.064),
            (0.445, 0.276, 0.26, 0.545, 0.072),
            (0.47, 0.266, 0.267, 0.511, 0.071),
        ],
    )
    for i in range(8):
        x = (i - 3.5) * 0.043
        m.panel("rubber", (x, 0.391, 0.54), (0.019, 0.087, 0.015), 0.005, (0.216, 0, -0.19))
    return m


def shoulder(s):
    m = Part(RIG, "Shoulder • counterweight " + str(s))
    lift = 0.061 if s == -1 else 0
    p = Vector((s * 0.473, 0.492 + lift, -0.016))
    m.tube("iron", p - UP * 0.38, p + UP * 0.072, 0.144, 10)
    m.panel("black", p, (0.363, 0.422, 0.533), 0.09, (-0.082, 0, -s * 0.205))
    # The load guard extends outwards. Its high rear edge breaks the skyline.
    m.panel("ochre", p + UP * 0.162, (0.386, 0.204, 0.546), 0.047, (-0.105, 0, -s * 0.34))
    m.panel("steel", p + UP * 0.263, (0.342, 0.037, 0.532), 0.016, (-0.105, 0, -s * 0.34))
    m.panel("iron", p + FRONT * 0.225, (0.311, 0.242, 0.103), 0.029, (0.091, 0, -s * 0.136))
    m.panel("black", p + FRONT * 0.28, (0.23, 0.147, 0.027), 0.011)
    if s < 0:
        m.digits("07", p + Vector((-0.069, 0.054, 0.299)), 0.109, "enamel")
    else:
        for i in range(4):
            m.panel(
                "enamel",
                p + Vector((-0.074 + 0.048 * i, 0.01, 0.301)),
                (0.02, 0.104, 0.016),
                0.002,
                (0, 0, -0.32),
            )
    for x in (-0.126, 0.126):
        v = p + RIGHT * x + FRONT * 0.276
        m.tube("nickel", v, v + FRONT * 0.015, 0.014, 6)
    m.tube("black", p + RIGHT * s * 0.115, p + RIGHT * s * 0.212, 0.155, 12)
    m.tube("steel", p + RIGHT * s * 0.203, p + RIGHT * s * 0.231, 0.121, 10)
    m.tube("iron", p + RIGHT * s * 0.218, p + RIGHT * s * 0.25, 0.072, 8)
    m.tube("patina", p + RIGHT * s * 0.241, p + RIGHT * s * 0.266, 0.034, 6)
    arm = p - UP * 0.34
    m.tube("black", arm - RIGHT * 0.133, arm + RIGHT * 0.133, 0.104, 10)
    piston(m, p + RIGHT * s * 0.12, arm + FRONT * 0.184, 0.048)
    for j in range(2):
        m.cable(
            "rubber",
            [
                p + Vector((s * x, y, z - 0.063 * j))
                for x, y, z in (
                    (0.08, 0.12, -0.067),
                    (0.14, 0.223, -0.182),
                    (0.126, 0.318, -0.246),
                    (0.049, 0.37, -0.29),
                    (-0.081, 0.37, -0.297),
                )
            ],
            0.024,
        )
    return m


def yoke():
    m = Part(RIG, "Fork rails • hydraulic lift")
    for s in (-1, 1):
        top = 1.177 if s > 0 else 1.046
        rack = Vector((s * 0.338, top, -0.273))
        m.panel("iron", (rack.x, 0.531, -0.274), (0.129, top + 0.085, 0.19), 0.021, (0, 0, -s * 0.07))
        m.panel("enamel", rack, (0.149, 0.171, 0.222), 0.026)
        m.panel("black", rack + FRONT * 0.104, (0.122, 0.095, 0.044), 0.015)
        m.panel("amber", rack + FRONT * 0.129, (0.093, 0.021, 0.014))
        m.tube("steel", rack - UP * 0.094, rack - UP * 0.441, 0.042, 8)
        m.tube("nickel", rack + FRONT * 0.117 - UP * 0.089, rack + FRONT * 0.117 - UP * 0.395, 0.024, 8)
        m.cable(
            "rubber",
            [
                rack - UP * 0.031,
                rack + RIGHT * s * 0.12,
                rack + RIGHT * s * 0.224 - UP * 0.123,
                rack + RIGHT * s * 0.237 - UP * 0.414,
            ],
            0.023,
        )
    m.tube("iron", (-0.25, 0.78, -0.19), (-0.33, 1.38, -0.24), 0.012, 6)
    return m


def press():
    m = Part(RIG, "Impact driver • finned nozzle")
    origin = Vector((-0.51, 0.151, 0.02))
    for mat, start, end, r in [
        ("rubber", 0, 0.357, 0.169),
        ("steel", 0.174, 0.402, 0.193),
        ("ochre", 0.241, 0.363, 0.203),
        ("black", 0.383, 0.629, 0.158),
        ("steel", 0.604, 0.729, 0.149),
        ("iron", 0.701, 0.806, 0.147),
        ("nickel", 0.787, 0.814, 0.136),
        ("black", 0.814, 0.827, 0.112),
        ("oxide", 0.826, 0.83, 0.079),
        ("signal", 0.83, 0.834, 0.061),
        ("rubber", 0.834, 0.837, 0.042),
    ]:
        m.tube(mat, origin + FRONT * start, origin + FRONT * end, r, 12)
    for i in range(8):
        traverse = Vector((cos(i * tau / 8), sin(i * tau / 8), 0))
        v = origin + traverse * 0.156
        m.tube("iron", v + FRONT * 0.425, v + FRONT * 0.716, 0.032, 6)
        m.tube("brass", v + FRONT * 0.66, v + FRONT * 0.762, 0.016, 6)
        v = origin + traverse * 0.123
        m.tube("black", v + FRONT * 0.811, v + FRONT * 0.818, 0.009, 6)
    m.cable(
        "rubber",
        [
            origin + Vector((x, y, z))
            for x, y, z in (
                (-0.102, 0.18, 0.35),
                (-0.184, 0.21, 0.181),
                (-0.203, 0.239, -0.053),
                (-0.148, 0.331, -0.12),
            )
        ],
        0.034,
    )
    return m


def lifter():
    m = Part(RIG, "Clamp • open jaws")
    p = Vector((0.56, 0.017, 0.19))
    m.panel("iron", p, (0.208, 0.425, 0.238), 0.041, (0.336, 0, -0.22))
    m.panel("oxide", p + UP * 0.048 + FRONT * 0.059, (0.241, 0.083, 0.237), 0.025, (0.336, 0, -0.22))
    for s in (-1, 1):
        knuckle = p - UP * 0.119 + RIGHT * 0.085 * s
        tip = knuckle - UP * 0.216 + RIGHT * s * 0.091 + FRONT * 0.15
        m.tube("enamel", knuckle, tip, 0.066, 6)
        m.tube("black", tip, tip - UP * 0.101 - RIGHT * s * 0.091, 0.052, 6, 0.019)
        m.tube("steel", knuckle - FRONT * 0.096, knuckle + FRONT * 0.079, 0.046, 8)
    return m


def legs(side):
    m = strut(side)
    plate = Vector((side * 0.283, -0.456, 0.321 + side * 0.096))
    m.panel("iron", plate, (0.256, 0.259, 0.113), 0.041, (0.17, 0, -0.22 * side))
    m.panel("enamel", plate + FRONT * 0.059, (0.194, 0.118, 0.043), 0.021, (0.17, 0, -0.22 * side))
    for j in (-1, 1):
        elbow = plate + RIGHT * j * 0.088
        m.tube("black", elbow, elbow + FRONT * 0.104, 0.021, 7)
    return m


def loader():
    return [
        carriage(),
        optics(),
        yoke(),
        shoulder(-1),
        shoulder(1),
        press(),
        lifter(),
        legs(-1),
        legs(1),
        shadow(),
    ]
