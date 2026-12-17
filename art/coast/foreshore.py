"""Deposits along the high-water line and the apron of the loading bay."""

from math import cos, sin, exp, hypot
from random import Random

from mathutils import Vector, noise

from forms import Part, RIGHT, FRONT, UP
from weather import color


def color_at(x, z, boxes):
    coarse = noise.noise(Vector((x * 0.55, z * 0.55, 4)))
    fines = noise.noise(Vector((x * 2.7, z * 2.7, 1)))
    sun = 0.85 + 0.14 * coarse + 0.07 * fines
    for box in boxes:
        cx, _, cz = box["p"]
        a, _, b = box["half"]
        d = hypot(max(abs(x - cx) - a, 0), max(abs(z - cz) - b, 0))
        sun *= 1 - 0.64 * exp(-d * d / 0.32)
        cast = hypot(max(abs(x - cx - 0.45) - a, 0), max(abs(z - cz - 0.15) - b, 0))
        sun *= 1 - 0.28 * exp(-cast * cast / 0.46)
    sun *= 0.62 + 0.38 * min(1, abs(x - 2) / 4)
    sky = Vector((0.9, 0.99, 1))
    return sky * sun


def beach(boxes):
    m = Part("yard", "Salt flat and slipway shadows")
    rng = Random(921)
    previous = []
    step = 0.32
    for j in range(86):
        z = -14 + j * step
        line = []
        for i in range(53):
            x = -8.5 + i * step
            px, pz = x + rng.uniform(-0.11, 0.11), z + rng.uniform(-0.11, 0.11)
            y = rng.uniform(-0.037, -0.008) - 0.21 * max(0, -px - 7.5)
            if px > -4:
                y *= 0.27
            line.append(((px, y, pz), color_at(px, pz, boxes)))
            if i and j:
                quad = [previous[i - 1], previous[i], line[i], line[i - 1]]
                mat = "sand"
                growth = noise.noise(Vector((px * 0.75, pz * 0.72, 9))) + 0.24 * sin(z * 2.1)
                if x < -6.5 or growth < -0.18:
                    mat = "wash"
                if -6.6 < x < -1.65 and growth > 0.12:
                    mat = "fern"
                if x > -1.65 and z < 8:
                    mat = "scree"
                m.face(mat, [p for p, c in quad], [c for p, c in quad])
        previous = line
    return m


def plate_tone(x, z, albedo):
    across = x + 0.42 * z
    sky = Vector((0.68, 0.78, 0.85))
    # The roof overhang blocks the low light. Patches of standing water
    # reflect the clearing between the cargo stack and the seawall.
    light = 0.61 + 0.34 * min(1, max(0, (across - 1.6) * 1.3))
    light -= 0.27 * exp(-((z - 5.22 - 0.21 * x) ** 2) / 0.73)
    light -= 0.23 * exp(-((x - 3) ** 2 + (z - 4.75) ** 2) * 1.8)
    wet = 0.23 * exp(-((across - 3.72) ** 2) * 2.1)
    return (sky * light + Vector((1, 0.89, 0.73)) * wet) * albedo


def pads():
    m = Part("yard", "Worn loading apron")
    rng = Random(778)
    for row in range(10):
        for col in range(4):
            x, z = -0.59 + col * 1.16, -4.58 + row * 1.55
            albedo = rng.uniform(0.86, 1.13)
            corners = [
                Vector((x + u, 0.006, z + v))
                for u, v in [
                    (-0.56, -0.68),
                    (-0.56, 0.68),
                    (-0.48, 0.76),
                    (0.48, 0.76),
                    (0.56, 0.68),
                    (0.56, -0.68),
                    (0.48, -0.76),
                    (-0.48, -0.76),
                ]
            ]
            m.face("scree", corners, [plate_tone(p.x, p.z, albedo) for p in corners])
            for s in (-1, 1):
                for t in (-1, 1):
                    hole = (x + s * 0.466, 0.008, z + t * 0.656)
                    m.tube("iron", hole, (hole[0], 0.011, hole[2]), 0.019, 6)
            if col == 0:
                for k in range(3):
                    a = Vector((x - 0.48, 0.012, z - 0.69 + k * 0.49))
                    m.stripe("ochre", a, a + FRONT * rng.uniform(0.25, 0.49), 0.092, UP)
    for x in (-1.36, -1.23):
        m.panel("iron", (x, 0, 2.4), (0.078, 0.056, 14.8), 0.01)
        m.panel("steel", (x, 0.028, 2.4), (0.032, 0.009, 14.8))
    for k in range(50):
        m.panel("black", (-1.3, 0.018, -4.8 + k * 0.3), (0.13, 0.01, 0.16))
    for i in range(110):
        x, z = rng.uniform(-1.1, 3.8), rng.uniform(-1, 9)
        reach = rng.uniform(0.03, 0.41)
        m.face("steel", [(x, 0.013, z), (x + 0.014, 0.013, z - 0.02), (x + 0.015, 0.013, z + reach)])
    for _ in range(240):
        z = rng.uniform(-3, 9)
        x = 3.74 - 0.42 * z + rng.uniform(-0.67, 0.66)
        if x < -1.11 or x > 3.74:
            continue
        p = Vector((x, 0.017, z))
        direction = Vector((0.75, 0, -0.66))
        v = Vector((0.66, 0, 0.75))
        size = rng.uniform(0.011, 0.119)
        tint = Vector((0.67, 0.79, 0.87)) * rng.uniform(0.52, 1.1)
        m.face(
            "nickel",
            [p - v * 0.006, p + direction * size, p + v * 0.011, p - direction * size],
            [tint] * 4,
        )
    return m


def blade(m, rng, p, scale, mat):
    angle = rng.uniform(0, 6.283)
    tangent = Vector((cos(angle), 0, sin(angle)))
    across = UP.cross(tangent) * scale * 0.063
    stalk = scale * (tangent * rng.uniform(0.39, 0.91) + UP * rng.uniform(0.45, 1.03))
    fold = p + stalk * 0.55
    tip = p + stalk + RIGHT * scale * 0.38
    shade = color("7B8467")
    sun = color("FFE5AF")
    m.face(
        mat, [p - across, p + across, fold + across, fold - across], [shade, shade, sun * 0.8, sun * 0.8]
    )
    m.face(mat, [fold - across, fold + across, tip], [sun * 0.8, sun * 0.8, sun])


def bloom(m, rng, p):
    tip = p + UP * rng.uniform(0.29, 0.55) + RIGHT * 0.105
    m.tube("fern", p, tip, 0.008, 5)
    for i in range(6):
        angle = i * 6.283 / 6
        tangent = Vector((cos(angle), 0.27, sin(angle)))
        mid = tip + tangent * 0.051
        width = tangent.cross(UP) * 0.026
        m.face(
            "petals",
            [tip, mid - width, tip + tangent * 0.092 + UP * rng.uniform(0.01, 0.054), mid + width],
            [color("BA5654"), color("FFDDE0"), color("FFE5EE"), color("FFDDE0")],
        )
    m.tube("lamp", tip, tip + UP * 0.029, 0.01, 6)


def wrack():
    plants = Part("yard", "Beach flax and Surdina")
    flint = Part("yard", "Scattered scree")
    rng = Random(42)
    for x, z, count in [
        (-4.4, 6, 24),
        (-4.9, 3.5, 23),
        (-3.7, 2.4, 19),
        (-2.2, 6.35, 8),
        (-5.58, 7.88, 22),
        (-4, -2, 32),
        (-6, -0.7, 29),
        (-2.2, 4, 8),
    ]:
        for i in range(count):
            point = Vector((x + rng.uniform(-0.86, 0.86), -0.026, z + rng.uniform(-0.64, 0.64)))
            size = rng.uniform(0.1, 0.45)
            for _ in range(rng.randrange(6, 14)):
                blade(plants, rng, point, size, rng.choice(("fern", "fern", "reed")))
            if i % 7 == 0:
                bloom(plants, rng, point)
    for _ in range(470):
        x, z = rng.uniform(-7.65, -1.42), rng.uniform(-5, 9)
        r = rng.uniform(0.016, 0.09)
        if x < -4 and rng.random() < 0.14:
            r *= 3.2
        tint = Vector((0.49, 0.53, 0.58))
        flint.face(
            "mantle",
            [
                (x - r, -0.001, z),
                (x, -0.001, z - r),
                (x + 1.6 * r, -0.001, z),
                (x + 0.5 * r, -0.001, z + 0.7 * r),
            ],
            [tint] * 4,
        )
        ring = [(x + cos(i * 1.257) * r, -0.017, z + sin(i * 1.257) * r * 0.77) for i in range(5)]
        for i in range(5):
            mat = rng.choice(("basalt", "shale", "scree"))
            flint.face(mat, [ring[i], ring[i - 1], (x + 0.23 * r, r * 0.59, z)])
    return [plants, flint]
