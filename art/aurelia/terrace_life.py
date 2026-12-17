"""Four stepped poses per group. The game decides which groups are still present."""

from terrace_props import CUP_X, CUP_Z, TABLE_Y


def gull(mesh, x, y, z, frame, scale):
    def part(material, dx, dy, dz, w, h, d):
        mesh.box(
            material,
            x + dz * scale,
            y + dy * scale,
            z + dx * scale,
            d * scale,
            h * scale,
            w * scale,
        )

    part("porcelain", 0, 0, 0, 0.11, 0.09, 0.29)
    part("porcelain", 0, 0.045, -0.13, 0.09, 0.09, 0.09)
    part("gold", 0, 0.026, -0.197, 0.05, 0.04, 0.063)
    rise = (0.052, 0.017, -0.034, 0.017)[frame]
    for side in (-1, 1):
        for i in range(3):
            part(
                "porcelain" if i != 2 else "marine",
                side * (0.10 + i * 0.096),
                0.02 + (i + 1) * rise,
                0.05 * (i - 1) ** 2,
                0.099,
                0.051,
                0.157 - i * 0.03,
            )


def life(mesh, frame):
    for i in range(4):
        phase = (i + frame) % 4
        x = CUP_X + (0.008, 0.032, 0.006, -0.022)[phase]
        y = TABLE_Y + 0.29 + i * 0.038 + frame * 0.009
        mesh.box("cloud", x, y, CUP_Z, 0.031, 0.04, 0.03, 0.87 + phase * 0.04)
    gull(mesh, -11, 10.7, 1, frame, 1.7)


def shore(mesh, frame):
    gull(mesh, -13, 9.3, 1, (frame + 2) % 4, 1.4)
    gull(mesh, -17, 9.8, 5, (frame + 3) % 4, 1.2)
    for i in range(3):
        x, z = -8.42 + i * 0.19, 7 + frame * 0.07 + i * 1.68
        mesh.box("flame", x, 0.075, z, 0.25, 0.15, 0.28)
        for side in (-1, 1):
            mesh.box("flame", x + 0.12, 0.14 + 0.04 * (frame % 2), z + side * 0.17, 0.08, 0.08, 0.1)
        mesh.box("marine", x + 0.1, 0.11, z, 0.05, 0.043, 0.116)
        mesh.box("lagoon", x - 3, -0.549, z + frame * 0.16, 0.18, 0.01, 0.5)


def garden(mesh, frame):
    # Paired prints in the sand, softening as the tide washes over them.
    for step in range(12):
        side = 1 if step % 2 else -1
        x, z = -6.68 + side * 0.112, 6 + step * 0.48
        mesh.patch("wash", x, 0.017, z, 0.115, 0.22, 0.93)
        mesh.patch("wash", x + 0.02, 0.017, z + 0.15, 0.085, 0.055, 0.93)
    # Tea towel looped over the top of the rail, free edge catching the breeze.
    mesh.box("porcelain", 2.4, 6.835, -5.1, 0.54, 0.04, 0.18)
    dz = (-0.04, -0.12, -0.16, -0.09)[frame]
    mesh.panel("porcelain", (2.13, 6.82, -5.18), (0.54, 0, 0), (0, -0.48, dz))
    mesh.panel("flame", (2.13, 6.48, -5.19 + 0.71 * dz), (0.54, 0, 0), (0, -0.06, dz * 0.125))
    for x, z in ((5.5, 6.2), (5.4, 7.4), (-3, 5), (6, 8), (2.8, 15.2)):
        for k in range(3):
            sway = (0.1, 0.14, 0.22, 0.15)[(k + frame) % 4]
            mesh.panel("fern", (x + k * 0.15, 0, z), (0.11, 0, 0), (0, 0.43, sway))

    for i, (x, y, z) in enumerate(
        ((4, 0.64, 10), (5, 1.24, 11), (-3, 0.66, 9), (-2, 0.88, 12), (6, 0.72, 3))
    ):
        phase = (frame + i) % 4
        height = (0.05, 0.08, 0.16, 0.08)[phase]
        for side in (-1, 1):
            w = 0.21 - height
            colour = "gold" if i % 2 else "petals"
            mesh.box(colour, x + side * w * 0.6, y + height, z + 0.04 * frame, w, height, 0.15)
        mesh.box("marine", x, y + height, z + 0.04 * frame, 0.035, 0.086, 0.14)
