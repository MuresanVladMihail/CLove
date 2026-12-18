"""First-person tools and variations for heat, idle and muzzle flash."""

from math import sin, cos, tau
from mathutils import Vector
from forms import Part, RIGHT, FRONT, UP
from storm.pneumatic import barrel, body, feed, glove, irons, jacket, riveter
from weather import color


def coils(m, z, radius):
    hub = FRONT * z + UP * 0.045
    for i in range(10):
        theta = tau * i / 10
        point = hub + (UP * cos(theta) + RIGHT * sin(theta)) * radius
        m.tube("brass", point, point - FRONT * 0.026, 0.008, 5)
    m.tube("steel", hub, hub - FRONT * 0.014, radius - 0.006, 12)


def induction(name, cells=0, flash=False):
    m = Part(name, "Induction probe • " + name)
    m.panel("black", (0, -0.045, 0.04), (0.209, 0.208, 0.452), 0.029)
    m.panel("oxide", (0, 0.05, 0.025), (0.237, 0.154, 0.362), 0.024)
    m.panel("iron", (0, 0.061, 0.16), (0.258, 0.181, 0.172), 0.022)
    m.panel("steel", (0, 0.077, 0.246), (0.223, 0.14, 0.026), 0.009)
    m.panel("glass", (0, 0.077, 0.26), (0.19, 0.109, 0.013), 0.006)
    for k in range(4):
        mat = "amber" if k < cells else "cyan"
        x = (k - 1.5) * 0.041
        m.panel(mat, (x, 0.068, 0.271), (0.026, 0.034 + 0.011 * k, 0.005))
    for sign in (-1, 1):
        m.panel("black", (sign * 0.113, 0.046, 0.09), (0.042, 0.092, 0.273), 0.009)
        m.panel("enamel", (sign * 0.093, 0.143, 0.168), (0.048, 0.045, 0.147), 0.009)
        m.panel("cyan", (sign * 0.093, 0.156, 0.243), (0.017, 0.007, 0.005))
        m.cable(
            "rubber",
            [
                (sign * x, y, z)
                for x, y, z in [
                    (0.095, 0.06, 0.153),
                    (0.158, 0.008, 0.077),
                    (0.16, 0.004, -0.11),
                    (0.092, 0.04, -0.24),
                ]
            ],
            0.013,
        )
    m.tube("black", (0, 0.045, -0.081), (0, 0.045, -0.49), 0.091, 12, 0.061)
    for k in range(5):
        z = -0.126 - k * 0.069
        coils(m, z, 0.092 - 0.006 * k)
        m.tube("cyan", (0, 0.045, z - 0.028), (0, 0.045, z - 0.042), 0.086 - 0.006 * k, 12)
    for k in range(5):
        m.panel("iron", (0, 0.13, -0.086 + k * 0.03), (0.156, 0.019, 0.016), 0.005)
    m.panel("cyan", (0, 0.143, 0.005), (0.027, 0.008, 0.139))
    m.panel("rubber", (0, -0.173, 0.182), (0.171, 0.131, 0.162), 0.029)
    m.panel("steel", (0, -0.239, 0.237), (0.193, 0.099, 0.156), 0.018)
    m.panel("olive", (0, -0.366, 0.285), (0.216, 0.195, 0.211), 0.028, (-0.29, 0, 0))
    if flash:
        origin = Vector((0, 0.045, -0.494))
        lit = color("BCFFFF")
        for i in range(14):
            angle = tau * i / 14
            side = RIGHT * cos(angle) + UP * sin(angle)
            m.face(
                "frost",
                [origin + side * 0.014, origin + side * 0.078 - FRONT * 0.17, origin - FRONT * 0.54],
                [lit, color("65D6FF"), lit],
            )
    return m


def weapons():
    parts = riveter()
    # The unlit muzzle is a separate pose, without the hot tip light.
    for item in (body(), barrel(), jacket(), irons(), feed(), glove()):
        item.model = "riveter"
        parts.append(item)
    for flash in (True, False):
        for cells in range(5):
            name = "arc" + str(cells) + ("_fire" if flash else "")
            parts.append(induction(name, cells, flash))
    pulse = Part("pulse", "Discharge")
    pulse.tube("cyan", FRONT * 0.29, -FRONT * 0.29, 0.046, 8)
    parts.append(pulse)
    return parts
