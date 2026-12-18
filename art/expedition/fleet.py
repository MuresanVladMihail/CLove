"""Island props around existing Box3D pivots. Local rover forward is -Z."""

from math import sin, cos, tau
from mathutils import Vector
from forms import Part, RIGHT, FRONT, UP
from weather import color


def tire(m, sign, z):
    center = Vector((0.97 * sign, -0.38, z))
    axis = RIGHT * sign
    for mat, start, end, r in [
        ("rubber", -0.19, 0.18, 0.437),
        ("black", 0.18, 0.213, 0.38),
        ("iron", 0.214, 0.239, 0.28),
        ("nickel", 0.24, 0.265, 0.159),
        ("oxide", 0.266, 0.279, 0.098),
    ]:
        m.tube(mat, center + axis * start, center + axis * end, r, 14)
    for k in range(14):
        angle = tau * k / 14
        rim = UP * cos(angle) + FRONT * sin(angle)
        m.panel("black", center + rim * 0.431, (0.395, 0.066, 0.137), 0, (angle, 0, sign * 0.08))
        if k % 2 == 0:
            hub = center + rim * 0.215 + axis * 0.241
            m.tube("steel", hub, hub + axis * 0.025, 0.026, 5)


def rover():
    m = Part("rover", "Heavy crawler • six wheel chassis")
    m.panel("rubber", (0, -0.268, 0), (1.6, 0.41, 3.54), 0.075)
    m.panel("oxide", (0, 0.029, 0), (1.85, 0.414, 3.41), 0.087)
    m.panel("ochre", (0, 0.277, -1.17), (1.74, 0.35, 1.04), 0.085, (-0.11, 0, 0))
    m.panel("iron", (0, 0.295, 1.11), (1.78, 0.44, 1.09), 0.065)
    # The upper cab is narrower than its crash frame.
    m.panel("black", (0, 0.75, -0.09), (1.603, 1, 1.64), 0.106)
    for s in (-1, 1):
        m.panel("glass", (s * 0.359, 0.798, -0.914), (0.662, 0.651, 0.058), 0.033)
        m.panel("glass", (s * 0.8, 0.786, -0.096), (0.046, 0.635, 1.34), 0.020)
        for z in (-0.844, 0.63, -0.173):
            m.panel("steel", (s * 0.795, 0.762, z), (0.096, 0.86, 0.083), 0.015)
        m.panel("enamel", (s * 0.827, 0.405, -0.09), (0.084, 0.195, 1.435), 0.027)
        m.panel("black", (s * 0.935, 0.122, 0), (0.47, 0.104, 3.44), 0.043)
        m.panel("oxide", (s * 0.948, 0.18, 0), (0.45, 0.065, 3.33), 0.023)
        m.cable(
            "steel",
            [
                (s * 0.76, 0.54, 0.49),
                (s * 0.82, 0.79, 0.51),
                (s * 0.82, 0.79, 1.51),
                (s * 0.79, 0.42, 1.59),
            ],
            0.039,
        )
        for z in (-1.229, 0, 1.229):
            tire(m, s, z)
        for end in (-1, 1):
            z = end * 1.721
            m.panel("iron", (s * 0.673, 0.083, z), (0.362, 0.246, 0.14), 0.053)
            m.panel(
                "lamp" if end < 0 else "alarm",
                (s * 0.675, 0.097, z + end * 0.073),
                (0.266, 0.087, 0.033),
                0.009,
            )
        m.panel("iron", (0, -0.213, s * 1.765), (1.81, 0.193, 0.18), 0.038)
        m.tube("nickel", (s * 0.494, -0.309, 1.83), (s * 0.494, -0.309, 1.932), 0.076, 8)
        m.panel("black", (s * 0.305, 0.842, 0.72), (0.549, 0.47, 0.104), 0.02)
        m.panel("glass", (s * 0.305, 0.842, 0.78), (0.466, 0.396, 0.028), 0.012)
    m.panel("enamel", (0, 1.244, -0.073), (1.827, 0.151, 1.827), 0.056)
    m.panel("iron", (0, 1.359, -0.06), (1.47, 0.112, 1.297), 0.038)
    m.panel("iron", (0, 1.471, -0.743), (1.153, 0.125, 0.177), 0.03)
    for i in range(6):
        m.panel("lamp", (-0.47 + i * 0.188, 1.47, -0.841), (0.153, 0.074, 0.029))
        m.panel("black", (0, 0.13 + i * 0.057, 1.675), (0.859, 0.035, 0.086))
    m.panel("black", (0, -0.016, 1.75), (0.62, 0.166, 0.024))
    m.digits("07", (-0.079, 0.039, 1.776), 0.115)
    m.panel("black", (0.49, 1.502, 0.401), (0.291, 0.231, 0.264), 0.021)
    m.tube("steel", (0.49, 1.55, 0.401), (0.49, 2.407, 0.51), 0.019, 6, 0.009)
    m.tube("alarm", (0.49, 2.4, 0.51), (0.49, 2.45, 0.514), 0.029, 6)
    for k in range(4):
        m.panel("steel", (0, 1.432, -0.401 + 0.237 * k), (1.261, 0.052, 0.061), 0.013)
    m.scuff(7, 0.22)
    return m


def patrol():
    body = Part("bot", "Surveyor • weather shield and lidar")
    body.panel("black", (0, 0.131, 0), (1.16, 0.684, 0.81), 0.121)
    body.panel("olive", (0, 0.432, 0.012), (1.21, 0.253, 0.886), 0.097, (-0.11, 0, 0))
    body.panel("glass", (0, 0.146, -0.402), (0.953, 0.265, 0.15), 0.041)
    body.panel("cyan", (0, 0.154, -0.481), (0.679, 0.054, 0.024))
    body.panel("iron", (0, -0.161, -0.1), (0.706, 0.249, 0.64), 0.046)
    for i in range(6):
        body.panel("black", ((i - 2.5) * 0.084, -0.139, -0.421), (0.041, 0.131, 0.035), 0, (0, 0, -0.19))
    for s in (-1, 1):
        body.panel("oxide", (s * 0.608, 0.104, 0), (0.213, 0.425, 0.572), 0.052)
        body.panel("iron", (s * 0.601, 0.338, 0.01), (0.274, 0.189, 0.673), 0.051)
        body.tube("black", (s * 0.603, 0.094, 0.344), (s * 0.603, 0.094, -0.344), 0.086, 8)
        body.panel("amber", (s * 0.361, 0.14, 0.399), (0.154, 0.086, 0.084), 0.018)
    body.tube("nickel", (0.416, 0.46, 0.206), (0.416, 1.067, 0.266), 0.017, 6)
    body.tube("amber", (0.416, 1.064, 0.266), (0.416, 1.13, 0.266), 0.03, 6)
    leg = Part("leg", "Surveyor • articulated ankle")
    leg.panel("iron", (0, -0.204, 0), (0.23, 0.474, 0.261), 0.029)
    leg.tube("black", (-0.174, -0.36, 0), (0.174, -0.36, 0), 0.15, 10)
    leg.panel("olive", (0, -0.595, -0.043), (0.298, 0.33, 0.324), 0.037)
    leg.panel("steel", (0, -0.815, -0.078), (0.348, 0.151, 0.51), 0.034)
    leg.panel("oxide", (0, -0.729, -0.18), (0.324, 0.08, 0.28), 0.018)
    return [body, leg]


def contact(name, x, z):
    m = Part(name, "Penumbra • " + name)

    def point(a):
        return Vector((x * cos(a), 0.045, z * sin(a)))

    for i in range(18):
        m.face(
            "frost",
            [(0, 0.045, 0), point(i * tau / 18), point((i + 1) * tau / 18)],
            [color("0E222D"), color("354A53"), color("354A53")],
        )
    return m


def beacon(name, light):
    m = Part(name, "Signal mast • " + name)
    for mat, y, h, r, tip in [
        ("iron", -0.89, 0.245, 0.624, 0.431),
        ("black", -0.657, 1.324, 0.335, 0.326),
        ("steel", 0.426, 0.248, 0.433, 0.333),
        (light, 0.673, 0.602, 0.223, 0.182),
        ("iron", 1.276, 0.116, 0.316, 0.231),
    ]:
        m.tube(mat, UP * y, UP * (y + h), r, 10, tip)
    for k in range(3):
        y = -0.404 + k * 0.204
        m.tube(light, UP * y, UP * (y + 0.057), 0.35, 10)
    for s in (-1, 1):
        m.panel("steel", (s * 0.32, 0.926, 0), (0.08, 0.824, 0.211), 0.019)
        m.panel("ochre", (s * 0.377, -0.092, 0), (0.123, 1.209, 0.271), 0.028)
        m.panel("black", (0, 0.229, s * 0.335), (0.31, 0.279, 0.04), 0.017)
        m.panel(light, (0, 0.229, s * 0.362), (0.161, 0.063, 0.023))
    return m


def crate():
    m = Part("cargo", "Sealed freight • grab handles")
    m.panel("olive", (0, 0, 0), (0.94, 0.94, 0.94), 0.06)
    for s in (-1, 1):
        m.panel("iron", (0, s * 0.422, 0), (1, 0.143, 1), 0.027)
        m.panel("oxide", (0, 0.084, 0.46 * s), (0.832, 0.152, 0.04))
        m.panel("black", (0, 0.072, 0.479 * s), (0.329, 0.174, 0.039), 0.012)
        m.panel("lamp", (0, 0.073, 0.504 * s), (0.141, 0.024, 0.014))
        m.panel("steel", (0.468 * s, 0.004, 0), (0.06, 0.704, 0.337), 0.021)
        for j in (-1, 1):
            m.panel("black", (s * 0.402, 0, j * 0.411), (0.178, 1, 0.173), 0.03)
    return m
