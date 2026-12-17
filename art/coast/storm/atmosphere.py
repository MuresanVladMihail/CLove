"""Squall over a tidal moon. All geometry and light are baked in Blender."""

from math import cos, exp, sin, sqrt
from random import Random

from mathutils import Vector, noise

from forms import Part, UP
from weather import basis, color, smooth, SEA_LEVEL

PLANET = Vector((-0.295, 0.421, 0.857)).normalized()
ANGULAR_RADIUS = 0.361
VAULT_M = 50
SUN_AZIMUTH = -0.622
VAULT_SEGMENTS = 180
VAULT_BANDS = 64
EMBER = color("FF8E53")
FIRE = color("FFE19C")
FOG = color("9FAFB1")


def billows(location, octaves=5):
    return noise.fractal(location, 1, 2.13, octaves, noise_basis="PERLIN_ORIGINAL")


def gas_giant(ray, base):
    # Tilt the band system relative to the shore. The narrow lit limb is
    # visible through gaps in the weather, under a deep planetary shadow.
    r = (ray - PLANET).length / ANGULAR_RADIUS
    if r >= 1:
        return base
    depth = sqrt(1 - r * r)
    latitude = (ray.y - 0.36 * ray.x) / ANGULAR_RADIUS
    shear = billows(Vector((ray.x * 9, latitude * 12, 5.1)), 4)
    flow = latitude * 21 + 0.97 * depth + shear * 0.56
    layers = sin(flow) * 0.042 + sin(flow * 2.7) * 0.026 + sin(flow * 5.7) * 0.021
    day = smooth(0.02, 0.94, -ray.x - ray.y * 0.68 + 0.27 - depth * 0.52)
    tint = color("573E57").lerp(color("E48878"), day)
    tint += Vector((1, 0.78, 0.62)) * (layers + 0.085 * shear)
    tint += color("FFC793") * ((1 - depth) ** 3) * (0.32 + 0.68 * day)
    return base.lerp(tint, smooth(1, 0.987, r) * smooth(0.04, 0.19, ray.y))


def light(ray):
    u, v = ray.x, ray.y
    offset = u - SUN_AZIMUTH
    band = exp(-offset * offset * 11)
    gap = band * exp(-(((v - 0.131) * 9) ** 2))
    air = color("B0B5AC").lerp(color("253348"), smooth(0.018, 0.35, v))
    air = air.lerp(EMBER, 0.79 * gap)
    air = gas_giant(ray, air)
    # Two distinct cloud decks, a warmer broken fringe and the cold
    # overhanging shelf. Perspective compresses both towards the horizon.
    h = max(0.095, 0.147 + v)
    site = Vector((u * 2.24 / h, (v * 5.1 + 0.19 * u) / h, 3.719))
    drift = billows(site, 6)
    detail = billows(site * 2.04 + Vector((1, 7, 5)))
    shelf = drift * 0.81 + 0.31 * detail + 0.135 * sin(v * 61 + u * 7)
    high = smooth(0.299, 0.51, v + 0.075 * sin(u * 7) + 0.065 * drift)
    clearing = exp(-((u + 0.3) ** 2 * 19 + (v - 0.224) ** 2 * 58))
    opacity = smooth(-0.42, 0.27, shelf + high * 0.43 + 0.12 - 0.48 * gap - 0.59 * clearing)
    dark = color("162337").lerp(color("556575"), smooth(0.91, -0.12, shelf + 0.24 * high))
    dark += color("F6BB87") * ((0.06 + 0.39 * gap) * smooth(0.64, -0.25, shelf))
    dark += Vector((0.1, 0.111, 0.13)) * detail
    rim = exp(-(((shelf + 0.2) * 7) ** 2)) * gap
    sky = air.lerp(dark, opacity * 0.987)
    sky += FIRE * (0.15 * rim + 0.16 * gap)
    # Shafts of sun through streaks of rain. Vary them along the wind.
    shaft = noise.noise(Vector((u * 62 + v * 29, 10.8, 4)))
    sky += EMBER * (0.21 * band * exp(-(((v - 0.094) * 14) ** 2)) * shaft)
    sun = exp(-((offset * 16) ** 2 + ((v - 0.118) * 38) ** 2))
    sky += FIRE * (0.94 * sun)
    horizon = FOG.lerp(color("FFBA80"), 0.62 * band)
    return horizon.lerp(sky, smooth(-0.015, 0.082, v))


def sky(camera):
    eye, forward, right = basis(camera)
    vault = Part("yard", "Nacre • cyclone over the western sea")
    last = []
    for j in range(VAULT_BANDS + 1):
        angle = -0.071 + 0.636 * j / VAULT_BANDS
        line = []
        for i in range(VAULT_SEGMENTS + 1):
            az = (i / VAULT_SEGMENTS - 0.5) * 1.78
            local = Vector((sin(az) * cos(angle), sin(angle), cos(az) * cos(angle)))
            ray = right * local.x + UP * local.y + forward * local.z
            line.append((eye + ray * VAULT_M, light(local)))
            if i and j:
                quad = (last[i - 1], last[i], line[i], line[i - 1])
                vault.face("frost", [p for p, c in quad], [c for p, c in quad])
        last = line
    return vault


def surf(camera):
    eye, forward, right = basis(camera)
    water = Part("yard", "Black channel • wind-driven whitecaps")
    rng = Random(621)
    for k in range(40):
        a, b = -8.0 - k * 1.1, -9.1 - k * 1.1
        coast = [(x, SEA_LEVEL, z) for x, z in [(a, 15), (a, -43), (b, -43), (b, 15)]]
        water.face("frost", coast, [color("456375").lerp(FOG, smooth(-9, -47, x)) for x, y, z in coast])
    for _ in range(1970):
        reach = rng.uniform(8.6, 42)
        drift = rng.uniform(-1.16, 0.19)
        p = eye + (forward + right * drift) * reach
        if p.x > -7.8:
            continue
        p.y = SEA_LEVEL + rng.uniform(0.012, 0.076)
        wind = right * rng.uniform(0.12, 1.14) * reach * 0.049
        wave = forward * rng.uniform(0.065, 0.31)
        crest = p + UP * rng.uniform(0.004, 0.075)
        lit = exp(-(((drift + 0.797) / rng.uniform(0.066, 0.47)) ** 2))
        foam = rng.random()
        shade = color("33465A").lerp(color("B8CED0"), foam**3)
        shade = shade.lerp(color("FFC697"), min(1, lit * foam * 1.95))
        water.face(
            "frost",
            [p - wind, crest + wave, p + wind, p - wave * 0.55],
            [shade * 0.83, shade * 1.24, shade, shade * 0.6],
        )
    return water


def rain(camera):
    eye, forward, right = basis(camera)
    rng = Random(1707)
    rain = Part("yard", "Driving rain • south-west wind")
    for i in range(496):
        reach = rng.uniform(2.6, 21)
        x, y = rng.uniform(-1.18, 1.17), rng.uniform(-0.58, 0.65)
        p = eye + (forward + right * x + UP * y) * reach
        if p.y < 0:
            continue
        w = right * max(0.0015, reach * 0.00039)
        drop = (right * 0.38 - UP) * rng.uniform(0.028, 0.145)
        tint = color("97AFBB") * rng.uniform(0.55, 1.15)
        rain.face("frost", [p - w, p + w, p + drop], [tint * 0.64, tint * 0.72, tint])
    return rain
