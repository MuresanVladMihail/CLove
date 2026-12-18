"""Freight handler. The shoulder sockets carry either a clamp or a pressure ram."""

from math import cos, sin, tau

from mathutils import Vector

from forms import Part, RIGHT, FRONT, UP
from weather import color

RIG = "porter"
HIP_HEIGHT = -0.181
DECK = -0.934


def piston(m, a, b, radius):
    start, end = Vector(a), Vector(b)
    m.tube("black", start, start.lerp(end, 0.64), radius)
    m.tube("ochre", start.lerp(end, 0.1), start.lerp(end, 0.52), radius * 1.04)
    m.tube("nickel", start.lerp(end, 0.59), end, radius * 0.62)
    m.tube("steel", start.lerp(end, 0.56), start.lerp(end, 0.64), radius * 1.17)


def strut(side):
    m = Part(RIG, "Walking ram " + str(side))
    hip = Vector((side * 0.177, HIP_HEIGHT, 0))
    knee = Vector((side * 0.285, -0.449, 0.15 + side * 0.096))
    ankle = Vector((side * 0.327, -0.765, -0.04 + side * 0.164))
    foot = Vector((ankle.x, DECK + 0.079, ankle.z + 0.087))
    m.tube("iron", hip, knee, 0.119, 8)
    m.tube("black", knee, ankle, 0.1, 8)
    piston(m, hip + RIGHT * side * 0.088 - FRONT * 0.064, ankle + RIGHT * side * 0.068, 0.055)
    piston(m, knee + FRONT * 0.042, ankle + FRONT * 0.124, 0.069)
    for p, r in ((knee, 0.111), (ankle, 0.084)):
        m.tube("steel", p - RIGHT * 0.133, p + RIGHT * 0.133, r, 10)
        m.tube("black", p + RIGHT * side * 0.122, p + RIGHT * side * 0.159, r * 0.73, 8)
        m.tube("nickel", p + RIGHT * side * 0.159, p + RIGHT * side * 0.174, r * 0.31, 6)
    m.panel("ochre", knee + FRONT * 0.082, (0.244, 0.205, 0.168), 0.044, (0.19, 0, -0.17 * side))
    m.panel("rubber", foot, (0.34, 0.157, 0.49), 0.034)
    m.panel("steel", foot + UP * 0.071, (0.321, 0.125, 0.402), 0.042)
    m.panel("ochre", foot + FRONT * 0.184 + UP * 0.067, (0.277, 0.112, 0.127), 0.026)
    for i in (-1, 0, 1):
        m.panel("black", foot + RIGHT * 0.087 * i + FRONT * 0.232, (0.048, 0.079, 0.053), 0.008)
    return m


def cage():
    m = Part(RIG, "Hoist • sliding carriage")
    m.panel("iron", (0, 0.322, -0.236), (0.648, 0.902, 0.329), 0.086)
    m.panel("black", (0, -0.124, 0), (0.516, 0.208, 0.43), 0.068)
    m.panel("steel", (0, 0.223, 0), (0.665, 0.544, 0.547), 0.11)
    m.panel("black", (0, 0.283, 0.187), (0.637, 0.362, 0.294), 0.069)
    m.panel("ochre", (0, 0.344, 0.304), (0.57, 0.231, 0.131), 0.048, (-0.13, 0, 0))
    m.panel("iron", (0, 0.142, 0.263), (0.408, 0.21, 0.203), 0.042)
    m.tube("black", (-0.56, 0.401, 0), (0.56, 0.401, 0), 0.128)
    for i in range(5):
        m.panel("steel", (0, 0.073 + i * 0.036, 0.361), (0.317, 0.018, 0.024))
    for sign in (-1, 1):
        m.cable(
            "black",
            [
                (sign * x, y, z)
                for x, y, z in (
                    (0.25, 0.214, 0.244),
                    (0.308, 0.11, 0.286),
                    (0.29, -0.079, 0.243),
                    (0.208, -0.21, 0.161),
                    (0.18, -0.178, 0.062),
                )
            ],
            0.031,
            8,
        )
        m.tube("nickel", (sign * 0.202, 0.47, 0.183), (sign * 0.31, 0.257, 0.293), 0.022)
        x = sign * 0.321
        m.panel("black", (x, 0.478, -0.276), (0.135, 1.063, 0.227), 0.028)
        m.panel("ochre", (x, 0.648, -0.191), (0.098, 0.628, 0.134), 0.016)
        m.panel("steel", (x, 0.908, -0.102), (0.113, 0.095, 0.269), 0.016)
        m.panel("nickel", (x, 0.954, 0.019), (0.092, 0.034, 0.064))
        m.panel("lamp", (x, 0.823, -0.115), (0.071, 0.064, 0.03))
        m.tube("steel", (sign * 0.192, 0.027, 0.275), (x, 0.346, 0.308), 0.032, 8)
        m.tube("nickel", (x, -0.068, 0.17), (x, 0.16, 0.17), 0.042)
        m.panel("iron", (sign * 0.167, -0.134, 0.209), (0.167, 0.143, 0.097), 0.023)
        m.tube("nickel", (sign * 0.166, -0.134, 0.241), (sign * 0.166, -0.134, 0.27), 0.031, 6)
        for i in range(3):
            u = sign * (0.138 + i * 0.05)
            m.stripe("black", (u, 0.301, 0.385), (u + 0.035, 0.398, 0.373), 0.029)
    m.panel("black", (0, 0.348, 0.383), (0.137, 0.135, 0.041), 0.013)
    m.digits("3", (-0.027, 0.401, 0.406), 0.105)
    return m


def optics():
    m = Part(RIG, "Survey head • rangefinder")
    m.tube("black", (0, 0.426, 0.076), (0, 0.642, 0.076), 0.18, 12)
    m.panel("iron", (0, 0.643, 0.088), (0.599, 0.376, 0.493), 0.091)
    m.panel("ochre", (0, 0.768, 0.119), (0.624, 0.171, 0.525), 0.066, (-0.1, 0, 0))
    m.panel("steel", (0, 0.809, 0.115), (0.462, 0.117, 0.346), 0.042, (-0.1, 0, 0))
    m.tube("iron", (-0.242, 0.71, -0.098), (-0.242, 1.136, -0.112), 0.019, 7)
    m.tube("amber", (-0.242, 1.136, -0.112), (-0.242, 1.16, -0.112), 0.02, 7)
    m.panel("black", (0, 0.64, 0.317), (0.537, 0.222, 0.14), 0.036)
    m.panel("rubber", (0, 0.64, 0.371), (0.504, 0.159, 0.059), 0.026)
    m.panel("iron", (0, 0.734, 0.381), (0.572, 0.045, 0.147), 0.014)
    m.panel("nickel", (0, 0.746, 0.446), (0.449, 0.009, 0.014))
    m.panel("steel", (0, 0.532, 0.332), (0.438, 0.076, 0.087), 0.018)
    m.panel("signal", (0.069, 0.648, 0.405), (0.245, 0.023, 0.014), 0.004)
    m.panel("iron", (0.092, 0.604, 0.409), (0.199, 0.038, 0.019), 0.008)
    for k in range(5):
        m.panel("rubber", (0.021 + 0.036 * k, 0.604, 0.42), (0.021, 0.031, 0.011))
    m.panel("steel", (0, 0.728, 0.399), (0.591, 0.054, 0.17), 0.014, (-0.17, 0, 0.048))
    m.panel("ochre", (0, 0.773, 0.376), (0.609, 0.074, 0.142), 0.023, (-0.17, 0, 0.048))
    for x, r in ((-0.117, 0.092),):
        center = Vector((x, 0.643, 0.394))
        for mat, off, scale in (
            ("steel", 0.021, 1),
            ("rubber", 0.029, 0.86),
            ("signal", 0.036, 0.67),
            ("rubber", 0.038, 0.48),
            ("lamp", 0.04, 0.22),
        ):
            m.tube(mat, center, center + FRONT * off, r * scale, 12)
    for sign in (-1, 1):
        m.tube("black", (sign * 0.24, 0.615, 0.114), (sign * 0.341, 0.615, 0.114), 0.134)
        m.tube("nickel", (sign * 0.342, 0.615, 0.114), (sign * 0.355, 0.615, 0.114), 0.064, 8)
        for i in range(3):
            m.panel("rubber", (sign * (0.134 + i * 0.027), 0.531, 0.381), (0.014, 0.042, 0.016))
    return m


def shoulder(side):
    m = Part(RIG, "Shoulder • load joint " + str(side))
    p = Vector((side * 0.483, 0.403, 0.017))
    m.tube("black", p - UP * 0.179, p + UP * 0.115, 0.151, 8)
    m.panel("ochre", p + UP * 0.045, (0.351, 0.359, 0.481), 0.075, (0.063, 0, -side * 0.19))
    m.panel("iron", p + FRONT * 0.211, (0.24, 0.148, 0.073), 0.027)
    m.panel("chalk", p + FRONT * 0.25 + UP * 0.024, (0.192, 0.04, 0.018))
    m.panel("orange", p + FRONT * 0.25 - UP * 0.026, (0.191, 0.035, 0.017))
    m.tube("iron", p + RIGHT * side * 0.125, p + RIGHT * side * 0.207, 0.132, 12)
    m.tube("steel", p + RIGHT * side * 0.206, p + RIGHT * side * 0.227, 0.09, 10)
    m.tube("black", p + RIGHT * side * 0.226, p + RIGHT * side * 0.237, 0.047, 6)
    for i in range(3):
        m.panel("steel", p + UP * (0.144 + i * 0.021) - FRONT * 0.097, (0.23, 0.017, 0.089))
    for k in (-1, 1):
        center = p + RIGHT * k * 0.08 + FRONT * 0.254
        m.tube("nickel", center, center + FRONT * 0.007, 0.013, 6)
    for k in range(4):
        center = p + RIGHT * (0.06 - 0.025 * k) + UP * 0.149 + FRONT * 0.199
        m.panel("black", center, (0.012, 0.063, 0.029), 0.003, (-0.5, 0, -0.55))
    m.cable(
        "rubber",
        [
            p + UP * 0.11 - FRONT * 0.112,
            p + UP * 0.321 - FRONT * 0.145,
            p + UP * 0.383 - RIGHT * side * 0.051 - FRONT * 0.213,
            p + UP * 0.39 - RIGHT * side * 0.123 - FRONT * 0.27,
        ],
        0.034,
    )
    elbow = p - UP * 0.32
    m.tube("steel", p, elbow, 0.103)
    m.tube("black", elbow - RIGHT * 0.126, elbow + RIGHT * 0.126, 0.11)
    m.cable(
        "black",
        [p - FRONT * 0.177, elbow - FRONT * 0.198, elbow - UP * 0.197, elbow + FRONT * 0.21],
        0.036,
    )
    piston(m, p + RIGHT * side * 0.092, elbow + FRONT * 0.118, 0.041)
    return m


def driver():
    m = Part(RIG, "Riveting head • pneumatic ram")
    pivot = Vector((-0.498, 0.082, 0))
    stages = [
        ("black", 0.0, 0.38, 0.158),
        ("steel", 0.23, 0.392, 0.177),
        ("ochre", 0.306, 0.464, 0.185),
        ("iron", 0.443, 0.631, 0.147),
        ("steel", 0.534, 0.588, 0.159),
        ("black", 0.618, 0.751, 0.131),
        ("nickel", 0.726, 0.777, 0.144),
        ("rubber", 0.77, 0.782, 0.116),
        ("signal", 0.778, 0.787, 0.061),
        ("lamp", 0.787, 0.79, 0.026),
    ]
    for mat, start, end, r in stages:
        m.tube(mat, pivot + FRONT * start, pivot + FRONT * end, r, 12)
    for i in range(6):
        angle = tau * i / 6
        arm = pivot + Vector((cos(angle), sin(angle), 0)) * 0.148
        m.tube("iron", arm + FRONT * 0.496, arm + FRONT * 0.716, 0.022, 6)
    return m


def clamp():
    m = Part(RIG, "Fork • opposing fingers")
    hinge = Vector((0.522, -0.119, 0.114))
    m.tube("black", hinge + UP * 0.22, hinge, 0.094)
    m.panel("steel", hinge, (0.206, 0.296, 0.278), 0.037, (0.34, 0, 0))
    for sign in (-1, 1):
        base = hinge + RIGHT * (0.069 * sign) - UP * 0.06
        tip = base + RIGHT * (0.092 * sign) - UP * 0.147 + FRONT * 0.086
        m.tube("ochre", base, tip, 0.06, 6)
        m.tube("iron", tip, tip - UP * 0.12 - RIGHT * sign * 0.048, 0.053, 6, 0.026)
    return m


def shadow():
    m = Part("footprint", "Contact penumbra")
    center = UP * 0.036
    for i in range(18):

        def rim(j):
            return Vector((0.687 * cos(tau * j / 18), 0.036, 0.426 * sin(tau * j / 18)))

        m.face("frost", [center, rim(i), rim(i + 1)], [color("10202A"), color("444A46"), color("444A46")])
    return m


def porter():
    return [cage(), optics(), shoulder(-1), shoulder(1), clamp(), driver(), strut(-1), strut(1), shadow()]
