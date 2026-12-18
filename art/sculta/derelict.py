"""Salt damage, failed services and traces of the last shift. Modelled in Sculta."""

from math import cos, sin, tau


def weeds(m, x, z, height, floor=0):
    # A few dense fans of dead reeds break through the seams.
    r = m.rng
    for i in range(13):
        angle = r.uniform(0, tau)
        reach = r.uniform(0.13, 0.56) * height
        h = r.uniform(0.35, 1) * height
        width = r.uniform(0.021, 0.063)
        blade = f"cone({width},0.002,{h},segs=4)"
        mat = r.choice(("olive", "fern", "reed", "reed", "patina"))
        m.add(
            blade,
            mat,
            (x + cos(angle) * reach, floor + h * 0.34, z + sin(angle) * reach),
            tilt=sin(angle) * 38,
            roll=-cos(angle) * 38,
        )


def wet_floor(m, x, z, reach, floor):
    # Low, irregular mineral rings under leaky pipes, displaced from the handrails.
    for i in range(8):
        scale = reach * m.rng.uniform(0.18, 0.72)
        p = (
            x + reach * m.rng.uniform(-0.74, 0.74),
            floor + i * 0.00055,
            z + reach * m.rng.uniform(-0.44, 0.44),
        )
        shape = f"cyl({scale},0.004,segs=9) | scale(1,0.56,1)"
        m.add(shape, "glass" if i > 2 else "mantle", p, spin=m.rng.uniform(-25, 25))


def last_shift(m):
    # Unfinished logs on the table. The mug remains exactly where it was.
    plate = m.plate
    for i in range(4):
        plate(
            "enamel" if i < 3 else "chalk",
            (4.88 + i * 0.06, 6.656 + i * 0.005, -5.65),
            (0.32, 0.004, 0.216),
            spin=9 - i * 7,
        )
    for i in range(4):
        plate(
            "iron",
            (5.061 + i * 0.009, 6.675, -5.707 + i * 0.038),
            (0.196, 0.003, 0.009),
            spin=-12,
        )
    plate("rust", (5.15, 6.667, -5.987), (0.847, 0.032, 0.016))
    # A clipboard and a long-dead service terminal inside the bay.
    for z in (-6, -10, -14):
        plate("rust", (4.57, 1.51, z), (0.052, 2.77, 0.732))
        plate("olive", (4.608, 1.578, z), (0.048, 2.41, 0.64))
        for i in range(5):
            plate("patina", (4.64, 2.34 - i * 0.51, z), (0.048, 0.026, 0.773))
        for i in range(9):
            h = m.rng.uniform(0.19, 1.23)
            plate(
                "rust",
                (4.637, 2.79 - h / 2, z + m.rng.uniform(-0.3, 0.3)),
                (0.017, h, 0.027),
            )
    plate("black", (4.714, 1.527, -10), (0.18, 0.747, 0.571), 0.025)
    plate("glass", (4.812, 1.61, -10), (0.024, 0.402, 0.478))
    for k in range(4):
        plate("brass", (4.84, 1.265, -9.85 - k * 0.105), (0.082, 0.049, 0.065))
    # Discarded papers caught against the pillar and the drain.
    for i in range(14):
        x, z = 4.93 + m.rng.uniform(-0.32, 2.1), -10 + m.rng.uniform(-1.45, 0.71)
        plate(
            m.rng.choice(("enamel", "olive", "patina")),
            (x, 0.059 + 0.001 * i, z),
            (0.19, 0.006, 0.28),
            spin=m.rng.uniform(-60, 60),
        )


def breach(m):
    # The western opening is still traversable. Bent bars hang from its lintel.
    plate = m.plate
    for z, h in [
        (-14.15, 1.36),
        (-13.72, 0.78),
        (-12.2, 0.57),
        (-11.67, 1.03),
        (-8.14, 1.18),
    ]:
        plate("rust", (1.62, 3.27 - h / 2, z), (0.138, h, 0.075), tilt=h * 7)
    plate("iron", (1.708, 2.614, -13.02), (0.124, 0.218, 3.462), tilt=14)
    plate("ochre", (1.779, 2.639, -13.02), (0.018, 0.053, 3.234), tilt=14)
    for x, z, d in [(3.68, -11.36, 2.41), (3.35, -11.2, 2.16), (6.12, -12.9, 1.65)]:
        m.cable(
            [
                (x - 0.42, 4.87, z - 0.25),
                (x - 0.11, 4.11, z),
                (x, 3.571, z + 0.58),
                (x + 0.09, 4.55 - d, z + 0.91),
                (x + 0.32, 4.31 - d, z + 1.23),
            ],
            0.033,
        )
        plate("brass", (x + 0.32, 4.31 - d, z + 1.23), (0.1, 0.171, 0.091), tilt=-41)
    for z in (-14, -10):
        wet_floor(m, 5.36, z, 1.32, 0.042)
        weeds(m, 4.65, z - 0.24, 0.619, 0.03)
        weeds(m, 4.57, z + 0.428, 0.296, 0.04)
    for z in (-8.34, -11.74, -13.83):
        weeds(m, 1.93, z, 0.88, 0.03)


def station(m):
    plate = m.plate
    last_shift(m)
    breach(m)
    for x, w in [(3, 3.2), (13, 5.15)]:
        m.rust((x, 4.537, -4.427), w, 2.57, 22)
        m.rust((x, 1.335, -4.391), w, 0.886, 11)
        m.scar((x, 1.503, -4.384), w, 0.291, 21)
    # A shutter has jammed at an angle and a whole bank of glass has gone dark.
    for x in (2.47, 12.31, 13.07):
        plate("glass", (x, 5.079, -4.401), (0.79, 0.491, 0.046))
    for x in (3.18, 13.74):
        for i in range(3):
            plate(
                "patina",
                (x, 5.21 - i * 0.142, -4.349),
                (1.321, 0.063, 0.065),
                roll=-11 + i * 2,
            )
    plate("rubber", (8.296, 7.732, -7.212), (0.923, 1.17, 0.065))
    plate("brass", (8.706, 7.687, -7.161), (1.873, 0.131, 0.062), roll=-17)
    m.cable(
        [
            (1.6, 5.671, -4.18),
            (2.03, 4.136, -3.93),
            (3.15, 3.35, -3.629),
            (4.38, 3.363, -3.69),
            (5.457, 4.312, -3.39),
        ],
        0.048,
    )
    m.cable(
        [
            (8.98, 5.63, -4.26),
            (9.08, 4.78, -3.52),
            (8.44, 3.85, -3.447),
            (8.365, 3.187, -3.39),
            (8.793, 2.571, -3.479),
        ],
        0.041,
    )
    plate("iron", (7.47, 3.623, -3.51), (2.35, 0.113, 0.194), roll=-11)
    plate("patina", (7.47, 3.646, -3.401), (2.11, 0.048, 0.054), roll=-11)
    for x, z in [
        (1.224, -3.612),
        (3.52, -3.31),
        (10.623, -3.552),
        (14.16, -3.8),
        (2.19, 0.1),
    ]:
        weeds(m, x, z, 0.682)
        weeds(m, x + 0.42, z + 0.231, 0.362)
    for x, z in [(5.61, -2.36), (4.36, 4.95), (9.96, -1.15)]:
        wet_floor(m, x, z, 1.07, 0.068)


def yard(m):
    plate = m.plate
    for x in (2.53, 5.53, 8.53, 11.53, 14.53):
        m.rust((x, 4.618, -4.831), 2.451, 1.65, 14)
        plate("glass", (x - 0.55, 5.081, -4.746), (0.506, 0.487, 0.069))
    for x in (1.67, 7.24, 10.05, 14.31):
        weeds(m, x, -4.19, 0.622)
        weeds(m, x + 0.246, -4.008, 0.357)
    m.cable(
        [
            (0.12, 4.718, -4.36),
            (1.21, 3.252, -4.329),
            (2.68, 2.092, -4.311),
            (3.674, 2.194, -4.33),
            (4.621, 3.186, -4.471),
            (5.64, 5.552, -4.481),
        ],
        0.05,
    )
    m.cable(
        [
            (3.95, 5.614, -4.38),
            (4.038, 4.321, -4.13),
            (3.88, 3.53, -4.036),
            (4.17, 2.903, -4.089),
        ],
        0.034,
    )
    # Salt stripes collect under the lip of each freight case.
    for x, y, z in [(0, 1.88, 16.66), (6.25, 2.16, 11.72), (-3, 1.56, 5.7)]:
        m.rust((x, y - 0.168, z + 0.069), 2.38, 0.966, 16)
        m.scar((x, y - 0.092, z + 0.071), 2.335, 0.128, 17)
        weeds(m, x - 0.896, z + 0.212, 0.372)
        weeds(m, x - 1.189, z + 0.147, 0.487)
    wet_floor(m, 2.189, 6.97, 0.754, 0.059)
    wet_floor(m, 6.47, 15.92, 1.211, 0.059)
