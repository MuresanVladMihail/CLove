"""Short eight-Hz ambient cycles. Each family disappears at a different beacon."""

from math import sin, cos, tau
from random import Random

from mathutils import Vector
from forms import Part, RIGHT, FRONT, UP
from foreshore import blade
from weather import color, SEA_LEVEL

FRAMES = 4


def seabird(m, origin, scale, phase):
    p = Vector(origin) + RIGHT * 0.032 * phase
    m.tube("enamel", p - RIGHT * 0.22 * scale, p + RIGHT * 0.17 * scale, 0.049 * scale, 5, 0.03 * scale)
    m.tube("ochre", p + RIGHT * 0.17 * scale, p + RIGHT * 0.26 * scale, 0.024 * scale, 5, 0.006 * scale)
    for sign in (-1, 1):
        reach = FRONT * sign
        arch = sin(phase * tau / FRAMES)
        elbow = p + (reach * 0.276 + UP * (0.088 + 0.102 * arch)) * scale
        tip = p + (reach * 0.66 + UP * (0.224 * arch - 0.02) - RIGHT * 0.186) * scale
        m.face(
            "enamel",
            [p - RIGHT * 0.123 * scale, p + RIGHT * 0.072 * scale, elbow, elbow - RIGHT * 0.172 * scale],
        )
        m.face("iron", [elbow, tip, elbow - RIGHT * 0.172 * scale])


def steam(m, frame):
    seabird(m, (-11, 10.7, 1), 1.81, frame)
    for k in range(5):
        phase = (k + frame) % 5
        a = Vector((5.13 + 0.019 * k + 0.016 * phase, 6.927 + 0.041 * k, -5.82 + 0.025 * sin(phase)))
        m.face(
            "frost",
            [a, a + FRONT * 0.024, a + RIGHT * 0.033 + UP * 0.044],
            [color("99A9AB"), color("778790"), color("B4BDBE")],
        )


def shore(m, frame):
    seabird(m, (-13, 9.3, 1), 1.4, (frame + 2) % FRAMES)
    seabird(m, (-17, 9.8, 5), 1.2, (frame + 3) % FRAMES)
    for i in range(3):
        p = Vector((-7.74, 0.043, 7 + frame * 0.046 + i * 1.68))
        m.tube("oxide", p, p + UP * 0.083, 0.138, 6, 0.086)
        for side in (-1, 1):
            step = 0.013 if frame % 2 else -0.013
            tip = p + FRONT * side * 0.17 + UP * (0.11 + step)
            m.tube("ochre", p, tip, 0.023, 5)
            m.tube("orange", tip, tip + RIGHT * 0.079, 0.039, 5, 0.01)
        fish = p - RIGHT * 3
        fish.y = SEA_LEVEL + 0.013
        m.tube("steel", fish, fish + FRONT * 0.37, 0.05, 5, 0.012)


def garden(m, frame):
    # The loose end of a drying cloth lifts from the rail.
    lift = (0.055, 0.128, 0.21, 0.122)[frame]
    start = Vector((2.13, 6.842, -5.13))
    end = start - UP * 0.477 - FRONT * lift
    m.face("enamel", [start, start + RIGHT * 0.54, end + RIGHT * 0.54, end])
    m.stripe("oxide", end + UP * 0.053, end + UP * 0.053 + RIGHT * 0.54, 0.043, -FRONT)
    for i in range(12):
        p = Vector((-6.68 + (-1) ** i * 0.112, 0.011, 6 + i * 0.48))
        m.face("wash", [p, p + RIGHT * 0.115, p + RIGHT * 0.115 + FRONT * 0.256, p + FRONT * 0.256])
    for i, (x, z) in enumerate(((5, 6), (-3, 5), (6, 8), (-4, 12))):
        rng = Random(170 + i)
        p = Vector((x, 0, z))
        for j in range(6):
            blade(m, rng, p, 0.385 + 0.049 * sin((frame + j) * tau / FRAMES), "fern")
        point = p + UP * (0.58 + 0.094 * cos(frame * tau / FRAMES)) + FRONT * (frame * 0.046)
        for s in (-1, 1):
            tip = point + RIGHT * (0.108 * s) + UP * (0.053 * sin(frame * tau / FRAMES))
            m.face("petals", [point, tip, tip + FRONT * 0.083, point + FRONT * 0.044])


def cycles():
    groups = []
    for key, builder in (("life", steam), ("shore", shore), ("garden", garden)):
        for i in range(FRAMES):
            m = Part(key + str(i), key + " • " + str(i))
            builder(m, i)
            groups.append(m)
    return groups
