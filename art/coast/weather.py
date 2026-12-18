"""An overcast sky vault, an eclipsing gas giant and broken sea reflections."""

from math import cos, exp, sin, sqrt
from random import Random

from mathutils import Vector, noise

from forms import Part, UP

# North-west is the open water side of the arena.
VAULT_RADIUS = 48
WORLD_GRID = 0.5
SEA_LEVEL = -0.12


def color(code):
    return Vector(tuple(x / 255 for x in bytes.fromhex(code)))


def smooth(low, high, x):
    t = max(0, min(1, (x - low) / (high - low)))
    return t * t * (3 - 2 * t)


def basis(camera):
    yaw = camera[3]
    seaward = Vector((sin(yaw), 0, -cos(yaw)))
    return Vector(camera[:3]), seaward, seaward.cross(UP)


def sky_color(d, along, seaward):
    # Project wind-sheared cloud layers onto the hemisphere. Light seeps
    # through a gap west of the station. The planet sits behind both layers.
    u, v = d.dot(along), d.y
    warm = exp(-((u + 0.58) ** 2 * 4 + (v - 0.14) ** 2 * 18))
    base = color("C3D1D1").lerp(color("263A57"), smooth(0.025, 0.54, v))
    base = base.lerp(color("FFE3AC"), warm * 0.83)
    axis = Vector((-0.29, 0.401, 0.869)).normalized()
    local = Vector((u, v, d.dot(seaward)))
    radius = 0.328
    distance = (local - axis).length / radius
    if distance < 1:
        depth = sqrt(1 - distance * distance)
        latitude = (v - 0.42 - 0.26 * (u + 0.31)) / 0.32
        flow = 9 * latitude + 0.35 * depth + noise.noise(Vector((u * 7, v * 14, 2))) * 0.25
        bands = sin(flow * 2) * 0.06 + sin(flow * 5) * 0.028 + sin(flow * 9) * 0.016
        gas = color("FFB287").lerp(color("7F455A"), smooth(-0.32, 0.27, u + 0.31))
        gas += Vector((1, 0.9, 0.72)) * (bands + (0.16 * (1 - depth)))
        base = base.lerp(gas, smooth(0.013, 0.233, v) * smooth(1, 0.982, distance))
    height = max(0.08, 0.26 + v)
    site = Vector((u * 1.6 / height, v * 6 / height + u * 0.37, 10.1))
    f = noise.fractal(site, 1, 2.1, 5, noise_basis="PERLIN_ORIGINAL")
    detail = noise.fractal(site * 2.7 + Vector((7, 0, 9)), 1, 2, 4, noise_basis="PERLIN_ORIGINAL")
    cover = smooth(-0.42, 0.34, f + 0.19 * detail + 0.15 * sin(v * 37 + u * 5) + 0.19 * (v - 0.24))
    front = color("A6B4BF").lerp(color("0E1E36"), smooth(-0.1, 0.71, f + v * 0.49))
    front += Vector((0.24, 0.15, 0.06)) * (warm * (1 - cover * 0.6))
    front += Vector((1, 1, 1)) * detail * 0.055
    clouded = base.lerp(
        front, cover * (0.97 - 0.48 * exp(-((u + 0.32) ** 2 * 15 + (v - 0.294) ** 2 * 38)))
    )
    opening = exp(-((u + 0.68) ** 2 * 17 + (v - 0.104) ** 2 * 107))
    clouded += Vector((0.42, 0.24, 0.093)) * opening
    return color("BFCFD0").lerp(clouded, smooth(-0.039, 0.106, v))


def sky(camera):
    eye, seaward, along = basis(camera)
    vault = Part("yard", "Squall and occultation")
    columns, rows = 202, 72
    last = []
    for j in range(rows + 1):
        angle = -0.07 + j * 0.64 / rows
        line = []
        for i in range(columns + 1):
            az = (i / columns - 0.5) * 1.82
            ray = (cos(az) * seaward + sin(az) * along) * cos(angle) + UP * sin(angle)
            line.append((eye + ray * VAULT_RADIUS, sky_color(ray, along, seaward)))
            if i and j:
                quad = [last[i - 1], last[i], line[i], line[i - 1]]
                vault.face("frost", [p for p, c in quad], [c for p, c in quad])
        last = line
    # Kiting shore birds, small enough to disappear into the squall.
    rng = Random(933)
    for i in range(8):
        x = -0.69 + i * 0.049
        y = 0.19 + 0.038 * sin(i * 0.75) + rng.uniform(-0.031, 0.031)
        p = eye + (seaward + along * x + UP * y) * 31
        span = rng.uniform(0.097, 0.284)
        for side in (-1, 1):
            fold = p + along * span * side + UP * span * 0.44
            tip = fold + along * span * side + UP * span * rng.uniform(-0.58, 0.44)
            vault.face("iron", [p, fold, p - UP * 0.061])
            vault.face("iron", [fold, tip, fold - UP * 0.052 - along * span * side * 0.31])
    return vault


def water(camera):
    eye, seaward, along = basis(camera)
    sea = Part("yard", "Tidal reach")
    rng = Random(21)
    # A gentle shoal at the beach drops into a cold, slate channel.
    for i in range(78):
        left = -8 - i * 0.66
        right = left - 0.66

        def tone(x):
            return color("427477").lerp(color("869FAA"), smooth(-10, -50, x))

        sea.face(
            "frost",
            [
                (left, SEA_LEVEL, 20),
                (left, SEA_LEVEL, -42),
                (right, SEA_LEVEL, -42),
                (right, SEA_LEVEL, 20),
            ],
            [tone(left), tone(left), tone(right), tone(right)],
        )
    for _ in range(1320):
        distance = rng.uniform(10, 48)
        drift = rng.uniform(-1.22, 0.55)
        p = eye + (seaward + along * drift) * distance
        p.y = SEA_LEVEL + rng.uniform(0.008, 0.04)
        wide = rng.uniform(0.08, 1.3) * distance / 19
        axis = along * wide
        crest = rng.choice(("527887", "365967", "9CB6BA", "ABB9B9", "425F70"))
        if abs(drift + 0.69) < rng.random() * 0.37:
            crest = rng.choice(("ECD8B6", "FFEAC7", "ACB3AC"))
        shade = color(crest)
        sea.face(
            "frost",
            [p - axis, p + seaward * 0.16, p + axis, p - seaward * rng.uniform(0.02, 0.2)],
            [shade] * 4,
        )
    for i in range(180):
        x, z = rng.uniform(-10.8, -8), rng.uniform(-13, 15)
        radius = rng.uniform(0.1, 0.83)
        tint = color(rng.choice(("D7E2D9", "9BC0C1", "F0EEE0")))
        sea.face(
            "frost",
            [
                (x, -0.045, z - radius),
                (x - 0.22, -0.052, z),
                (x, -0.045, z + radius),
                (x + 0.28, -0.056, z),
            ],
            [tint] * 4,
        )
    return sea


def spire(m, rng, x, z, width, depth, height, distant):
    # Split basalt columns along the same fault. Courses snap to half metres.
    x, z, height = (round(k / WORLD_GRID) * WORLD_GRID for k in (x, z, height))
    sides = rng.choice((5, 6, 7))
    angle = rng.uniform(0, 1.3)
    plan = [
        (
            cos(angle + 6.283 * i / sides) * rng.uniform(0.78, 1.08) * width,
            sin(angle + 6.283 * i / sides) * rng.uniform(0.85, 1.1) * depth,
            rng.uniform(-0.06, 0.08),
        )
        for i in range(sides)
    ]
    lean = rng.uniform(0.07, 0.24)
    tint = rng.uniform(0.68, 1.1)
    mat = rng.choice(("basalt", "shale", "mantle"))
    previous = []
    for elevation, scale in ((-0.09, 1.14), (0.32, 1), (0.89, 0.8), (1, 0.57)):
        points = [
            Vector(
                (
                    x + dx * scale + lean * elevation * height,
                    height * (elevation + t * elevation) - 0.12,
                    z + dz * scale,
                )
            )
            for dx, dz, t in plan
        ]
        if previous:
            for i, b in enumerate(points):
                ring = [previous[i - 1], points[i - 1], b, previous[i]]
                n = (ring[1] - ring[0]).cross(ring[3] - ring[0]).normalized()
                sun = max(0, n.dot(Vector((-0.75, 0.65, 0.1))))
                base = color("90A4AD") if distant else color("6D777D")
                value = (0.52 + 0.54 * sun + 0.22 * n.y) * tint
                if distant:
                    value = 0.86 + 0.17 * sun
                gradient = [base * (value * (0.71 + 0.32 * p.y / height)) for p in ring]
                m.face(
                    "frost" if distant else mat,
                    ring,
                    (
                        gradient
                        if distant
                        else [
                            (g * 1.93).lerp(color("E4F0FB"), 0.51 * exp(-max(0, p.y) / 1.4))
                            for g, p in zip(gradient, ring)
                        ]
                    ),
                )
        previous = points
    m.face(
        "frost" if distant else "scree",
        previous[::-1],
        [color("A9B6BA") if distant else color("E2D7BE")] * sides,
    )


def cliffs():
    m = Part("yard", "Windward basalt")
    rng = Random(314)
    for i in range(13):
        t = i / 12
        spire(m, rng, -43, -30 + 40 * t, 4.5, 4.5, 1 + abs(sin(t * 11)) * rng.uniform(0.34, 1.49), True)
    for x, z, w, h in [
        (-27, -9, 4, 5),
        (-23, -4, 2, 3),
        (-7, -17, 5, 9),
        (-3, -14, 4, 5),
        (-12, -23, 5, 7),
        (-5, -27, 5, 11),
        (-19, -16, 3, 3),
    ]:
        spire(m, rng, x, z, w, w * 0.9, h, False)
        for _ in range(19):
            angle = rng.uniform(0, 6.283)
            r = rng.uniform(0.32, 1.22)
            size = w * rng.uniform(0.13, 0.5)
            spire(
                m,
                rng,
                x + cos(angle) * w * r,
                z + sin(angle) * w * r,
                size,
                size,
                h * (1.3 - r * 0.78) * rng.uniform(0.54, 1.09),
                False,
            )
    return m
