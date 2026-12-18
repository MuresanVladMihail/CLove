"""An all-around sky, tidal shelf and weather shared by the two playable maps."""

from math import cos, exp, sin, tau
from random import Random

from mathutils import Vector, noise
from foreshore import blade, bloom
from forms import Part, RIGHT, FRONT, UP
from storm.atmosphere import light, FOG, SEA_LEVEL
from storm.headland import block, cableway
from weather import basis, color, smooth

HORIZON_M = 156
WATER_EDGE_X = -8
SKY_RADIUS_M = 50
CLOUD_ARC = 1.22
SUN_GLOW = color("FFCE94")


def angles():
    # Keep the finest gradation around the sun. The storm behind the
    # station needs far fewer vertices than the breaks in the cloud front.
    near = [-CLOUD_ARC + i * 2 * CLOUD_ARC / 142 for i in range(142)]
    far = [CLOUD_ARC + i * (tau - 2 * CLOUD_ARC) / 80 for i in range(81)]
    return near + far


def vault(camera):
    _, forward, right = basis(camera)
    sky = Part("sky", "Nacre • 360 degree cloud deck")
    latitudes = [-1.56, -0.44, -0.13] + [-0.066 + i * 0.65 / 41 for i in range(42)]
    latitudes += [0.68, 0.82, 0.96, 1.12, 1.32, 1.49, 1.56]
    bearings = angles()
    last = []
    for elevation in latitudes:
        line = []
        for i, angle in enumerate(bearings):
            d = Vector((sin(angle) * cos(elevation), sin(elevation), cos(angle) * cos(elevation)))
            ray = forward * d.z + right * d.x + UP * d.y
            back = color("243044").lerp(FOG, smooth(0.56, 0.007, d.y))
            tint = back.lerp(light(d), smooth(0.02, 0.39, d.z)) if elevation > -0.04 else FOG
            line.append((ray * SKY_RADIUS_M, tint))
            if last and i:
                ring = (last[i - 1], last[i], line[i], line[i - 1])
                sky.face("frost", [v[0] for v in ring], [v[1] for v in ring])
        last = line
    for a, b in zip(last, last[1:]):
        sky.face("frost", [a[0], b[0], UP * SKY_RADIUS_M], [a[1], b[1], a[1]])
    return sky


def water():
    sea = Part("ocean", "Offshore current and foam")
    rng = Random(621)
    for k in range(48):
        a, b = WATER_EDGE_X - 3 * k, WATER_EDGE_X - 3 * k - 3
        for z in range(-HORIZON_M, HORIZON_M, 6):
            corners = [(x, SEA_LEVEL, v) for x, v in [(a, z + 6), (a, z), (b, z), (b, z + 6)]]
            sea.face(
                "frost", corners, [color("2F485B").lerp(FOG, smooth(-8, -57, x)) for x, y, v in corners]
            )
    for i in range(5300):
        reach = rng.uniform(1, 43)
        x = WATER_EDGE_X - reach
        z = rng.uniform(-47, 46) if i < 3600 else rng.uniform(-5, 17)
        p = Vector((x, SEA_LEVEL + rng.uniform(0.012, 0.065), z))
        scale = 0.52 + reach * 0.043
        wind = Vector((0.56, 0, -0.82)) * rng.uniform(0.09, 0.956) * scale
        breaker = Vector((0.74, 0, 0.24)) * rng.uniform(0.066, 0.24) * scale
        shine = exp(-(((z - 8.3 + 0.14 * reach) / (4 + 0.38 * reach)) ** 2))
        foam = rng.random()
        shade = color("2A4157").lerp(color("B8CED0"), foam**3).lerp(SUN_GLOW, min(1, shine * foam * 1.65))
        sea.face(
            "frost",
            [p - wind, p + breaker + UP * 0.065, p + wind, p - breaker * 0.55],
            [shade * 0.79, shade * 1.25, shade, shade * 0.6],
        )
    return sea


def rain():
    # Four short staggered poses keep the shower moving without moving
    # it with the player. Keep rain out of the hangar and off its floor.
    rng = Random(1707)
    frames = [Part("rain" + str(i), "Squall • " + str(i + 1)) for i in range(4)]
    for _ in range(1720):
        x, z = rng.uniform(-11, 18), rng.uniform(-37, 34)
        if 0.6 < x < 16.5 and -18 < z < -3.7:
            continue
        y = rng.uniform(0, 11)
        width = (RIGHT + FRONT) * rng.uniform(0.0018, 0.004)
        fall = (RIGHT * 0.36 - UP) * rng.uniform(0.07, 0.22)
        shade = color("95ADBE") * rng.uniform(0.6, 1.1)
        for i, frame in enumerate(frames):
            h = (y - i * 0.25) % 11
            p = Vector((x - 0.36 * h, h, z))
            if 0.5 < p.x < 16.5 and -18 < z < -3.7:
                continue
            frame.face("frost", [p - width, p + width, p + fall], [shade * 0.64, shade * 0.74, shade])
    return frames


def fault(m, rng, x, z, radius, height, far=False):
    base = Vector((x, 0, z))
    lean = Vector((0.22, 0, -0.08))
    block(m, rng, base, radius, height, lean, far)
    if far:
        return
    for i in range(9):
        angle = i * tau / 9
        r = rng.uniform(0.58, 1.05)
        p = base + Vector((cos(angle), 0, sin(angle))) * radius * r
        block(m, rng, p, radius * rng.uniform(0.17, 0.43), height * rng.uniform(0.28, 0.66), lean, False)


def headlands(model, camera, edges):
    rock = Part(model, "Fault line • basalt shelves")
    rng = Random(81)
    for x, z, w, h in edges:
        fault(rock, rng, x, z, w, h)
    for i in range(43):
        z = rng.uniform(-49, 41)
        fault(rock, rng, rng.uniform(-51, -31), z, rng.uniform(1.7, 5), rng.uniform(1.4, 6), True)
    for x, z, w, h in [(-25, -8, 3.6, 6), (-21, -3, 1.62, 2.4), (-17, -18, 2, 3.4), (-17, 25, 4, 8)]:
        fault(rock, rng, x, z, w, h)
    freight = cableway(camera)
    freight.model = model
    return [rock, freight]


def ground(model, limits, boxes):
    start, end, east = limits
    deck = Part(model, "Tidal flats • wet sand and windbreak")
    previous = []
    for z in range(start, end + 1):
        row = []
        for x in range(WATER_EDGE_X - 2, east + 1):
            n = noise.noise(Vector((x * 0.35, z * 0.27, 4)))
            shade = 0.82 + 0.17 * n
            for b in boxes:
                cx, _, cz = b["p"]
                w, _, d = b["half"]
                dist = max(0, abs(x - cx) - w) ** 2 + max(0, abs(z - cz) - d) ** 2
                shade *= 1 - 0.56 * exp(-dist / 0.95)
            tint = Vector((0.86, 0.94, 1)) * shade
            # Keep the low-resolution foundation below the entire detailed slipway.
            under_apron = -9 <= x <= 9 and -15 <= z <= 15
            y = -0.114 if under_apron else -0.021
            row.append(((x, min(y, 0.48 * (x + 8) + y), z), tint))
            if not previous or len(row) == 1:
                continue
            i = len(row) - 1
            q = [previous[i - 1], previous[i], row[i], row[i - 1]]
            mat = "sand" if x < 0 else "scree"
            if x < -6:
                mat = "wash"
            elif abs(x - 1.75 * sin(z * 0.23)) > 2 and (x < 0 or z > 0 or z < -18) and n > 0.02:
                mat = "fern"
            deck.face(mat, [v[0] for v in q], [v[1] for v in q])
        previous = row
    return deck


def flora(model, z_min, z_max):
    m = Part(model, "Salt grass • islands of vegetation")
    rng = Random(5207)
    for k in range(218):
        z = rng.uniform(z_min, z_max)
        x = rng.uniform(-7.74, 13.2)
        if abs(x - 1.6 * sin(z * 0.23)) < 2.78 or (x > -1.6 and -19 < z < 12):
            continue
        p = Vector((x, 0, z))
        for i in range(rng.randint(3, 8)):
            tuft = p + Vector((rng.uniform(-0.292, 0.292), 0, rng.uniform(-0.182, 0.182)))
            blade(m, rng, tuft, rng.uniform(0.16, 0.53), "reed" if i % 3 else "fern")
        if k % 11 == 0:
            bloom(m, rng, p)
    return m
