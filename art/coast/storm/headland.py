"""Broken volcanic coast, wind farm and the old freight line."""

from math import cos, exp, sin, tau
from random import Random

from mathutils import Vector

from forms import Part, RIGHT, UP
from weather import basis, color, WORLD_GRID
from storm.atmosphere import FOG


def block(m, rng, center, radius, height, lean, distant):
    # Displace a shared stack of shelves rather than adding unrelated boulders.
    sides = rng.randint(5, 8)
    base = Vector(
        (round(center.x / WORLD_GRID) * WORLD_GRID, -0.35, round(center.z / WORLD_GRID) * WORLD_GRID)
    )
    tilt = rng.uniform(-0.17, 0.145)
    phase = rng.random()
    outline = []
    for i in range(sides):
        angle = i * tau / sides + phase
        outline.append(Vector((cos(angle), 0, sin(angle))) * rng.uniform(0.85, 1.14))
    hue = color("515E68").lerp(color("838A86"), rng.random())
    rings = []
    for z, spread in [(0.0, 1.18), (0.33, 0.86), (0.51, 0.89), (0.6, 0.64), (0.94, 0.48), (1, 0.19)]:
        row = []
        for axis in outline:
            cut = axis * (radius * spread * rng.uniform(0.87, 1.07))
            up = z * height * (1 + tilt * axis.x)
            row.append(base + cut + UP * up + lean * up)
        rings.append(row)
    for lower, upper in zip(rings, rings[1:]):
        for i, p in enumerate(upper):
            points = [lower[i - 1], upper[i - 1], p, lower[i]]
            normal = (points[1] - points[0]).cross(points[3] - points[0]).normalized()
            exposure = max(0, normal.dot(Vector((-0.92, 0.28, 0.2))))
            light = hue * (0.46 + 0.28 * normal.y + exposure * 0.42)
            light += color("CEA17C") * (exposure**6) * 0.21
            tones = []
            for v in points:
                mist = 0.61 * exp(-max(0, v.y) / 2.37)
                mist += 0.23 * exp(-(((v.y - 3.52) / 0.67) ** 2))
                if distant:
                    mist = 0.52 + 0.39 * exp(-max(0, v.y) / 3.2)
                tones.append(light.lerp(FOG, mist))
            m.face("frost", points, tones)
    m.face("frost", rings[-1][::-1], [hue * 1.35] * sides)


def crags(camera):
    m = Part("yard", "Fracture zone • tilted basalt beds")
    rng = Random(81)
    eye, forward, right = basis(camera)
    for i in range(52):
        drift = rng.uniform(-1.22, 0.42)
        point = eye + (forward + right * drift) * rng.uniform(26, 35)
        elevation = (1.76 + abs(sin(drift * 12.6)) ** 5 * 2.35) * rng.uniform(0.47, 1.32)
        block(m, rng, point, rng.uniform(1, 3.54), elevation, RIGHT * 0.21, True)
    # Framing faults on either side leave a light path behind the target.
    for x, z, w, h in [
        (-25, -8, 3.6, 6),
        (-21, -3, 1.62, 2.4),
        (-6, -18, 4, 9.5),
        (-4, -14, 2.7, 5.5),
        (-12, -25, 4, 9),
        (-5, -28, 3, 13),
        (-17, -18, 2, 3.4),
    ]:
        point = Vector((x, 0, z))
        fault = Vector((0.25, 0, -0.091))
        block(m, rng, point, w, h, fault, False)
        for i in range(27):
            angle = rng.random() * tau
            r = rng.uniform(0.36, 1.42)
            offset = Vector((cos(angle), 0, sin(angle))) * w * r
            block(
                m,
                rng,
                point + offset,
                w * rng.uniform(0.10, 0.51),
                max(0.73, (1.41 - 0.75 * r) * h * rng.uniform(0.48, 1.21)),
                fault,
                False,
            )
    return m


def beacon(m, foot, height):
    crown = foot + UP * height
    m.tube("iron", foot, crown, 0.175, 7, 0.074)
    m.tube("alarm", crown, crown + UP * 0.135, 0.077, 8)
    for k in range(2):
        top = crown - UP * (0.21 + k * 0.36)
        m.tube("black", top - RIGHT * 0.764, top + RIGHT * 0.764, 0.034, 5)
    return crown


def cableway(camera):
    eye, forward, right = basis(camera)
    m = Part("yard", "Freight gondolas • north pier")
    # Two decommissioned shear legs above the waterline.
    frames = []
    for u, height, depth in [(-0.98, 5.76, 18), (-0.425, 7.36, 26)]:
        foot = eye + (forward + right * u) * depth
        foot.y = -0.3
        top = foot + UP * height + right * 0.66
        for sign in (-1, 1):
            a = foot + right * sign * 0.76
            b = top + right * sign * 0.24
            m.tube("iron", a, b, 0.123, 7, 0.086)
            m.tube("black", foot + forward * sign * 0.65, b, 0.086, 6)
            for i in range(5):
                lower = a.lerp(b, i / 5)
                upper = a.lerp(b, (i + 1) / 5) - right * sign * (1.52 - 1.04 * (i + 1) / 5)
                m.tube("steel", lower, upper, 0.048, 5)
        m.panel("iron", top, (1.71, 0.42, 0.9), 0.053)
        m.panel("oxide", top + UP * 0.209, (1.9, 0.172, 1.03))
        m.panel("lamp", top - forward * 0.51, (0.53, 0.109, 0.11))
        beacon(m, top, 1.16)
        frames.append(top)
    for i, drop in enumerate((0.71, 1.09, 1.89)):
        path = [
            frames[0].lerp(frames[1], j / 24) - UP * drop * sin(j * tau / 48) - UP * 0.12 * i
            for j in range(25)
        ]
        m.cable("black", path, 0.018, 5)
        if i == 2:
            trolley = path[10]
            m.tube("black", trolley, trolley - UP * 0.63, 0.047)
            m.panel("iron", trolley - UP * 0.84, (0.74, 0.47, 0.59), 0.041)
            m.panel("oxide", trolley - UP * 0.69, (0.76, 0.093, 0.65))
    return m
