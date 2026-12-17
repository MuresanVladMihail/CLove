"""Small-scale geometry in the terrace study. All dimensions in metres."""

from math import cos, sin, tau

CUP_X, CUP_Z = 5.13, -5.82
TABLE_Y = 6.65


def deck(mesh):
    mesh.box("deck", 8.5, 5.7, -11, 15.6, 0.38, 12.7)
    for x in range(1, 8):
        mesh.patch("marine", x, 5.891, -6, 0.025, 2.4)
        mesh.patch("porcelain", x + 0.5, 5.895, -5.27, 0.85, 0.067)
        mesh.patch("marine", x, 5.9, -5.45, 0.09, 0.09)
        mesh.box("marine", x, 6.32, -5.1, 0.08, 0.91, 0.08)
        mesh.box("deck", x, 6.03, -5.1, 0.125, 0.25, 0.125)
        mesh.box("porcelain", x, 6.62, -5.1, 0.103, 0.18, 0.103)
        mesh.box("marine", x, 6.71, -5.1, 0.125, 0.08, 0.125)
    for y in (6.25, 6.74):
        mesh.box("marine", 4, y, -5.1, 6.08, 0.08, 0.08)
    mesh.box("flame", 4, 6.79, -5.1, 6.16, 0.038, 0.12)
    mesh.box("porcelain", 4, 6.77, -5.156, 6.12, 0.025, 0.02)
    for x in range(2, 7):
        mesh.box("porcelain", x, 6.789, -5.1, 0.125, 0.044, 0.124)
    table(mesh)


def table(mesh):
    y = TABLE_Y
    mesh.box("marine", 5.2, y - 0.43, -5.9, 0.25, 0.85, 0.25)
    mesh.box("deck", 5.2, y - 0.11, -5.9, 1.08, 0.12, 0.87)
    mesh.box("marine", 5.2, y - 0.05, -5.9, 1.125, 0.1, 0.875)
    mesh.patch("porcelain", 5.2, y + 0.002, -5.9, 1.105, 0.85)
    # A spiral-bound pocket logbook with a tucked-in page marker.
    mesh.patch("deck", 5.49, y + 0.005, -5.8, 0.4, 0.72, 0.83)
    mesh.box("glass", 5.45, y + 0.025, -5.8, 0.375, 0.047, 0.625)
    mesh.box("porcelain", 5.48, y + 0.051, -5.8, 0.31, 0.01, 0.58)
    for i in range(8):
        mesh.box("marine", 5.29, y + 0.055, -5.55 - 0.069 * i, 0.08, 0.024, 0.016)
    for i in range(6):
        mesh.patch("deck", 5.47, y + 0.058, -5.61 - 0.05 * i, 0.21, 0.01)
    mesh.patch("petals", 5.51, y + 0.059, -5.57, 0.043, 0.19)
    mug(mesh, CUP_X, y, CUP_Z)


def mug(mesh, x, y, z):
    mesh.patch("deck", x - 0.06, y + 0.004, z, 0.41, 0.25)
    mesh.patch("marine", x, y + 0.006, z, 0.235, 0.235, 0.9)
    mesh.box("flame", x, y + 0.115, z, 0.216, 0.224, 0.216)
    mesh.box("porcelain", x, y + 0.055, z, 0.222, 0.056, 0.222)
    mesh.box("marine", x, y + 0.23, z, 0.229, 0.02, 0.229)
    mesh.patch("porcelain", x, y + 0.241, z, 0.214, 0.214)
    mesh.patch("tea", x, y + 0.243, z, 0.178, 0.178)
    for dy in (0.071, 0.19):
        mesh.box("flame", x, y + dy, z + 0.145, 0.044, 0.034, 0.11)
    mesh.box("flame", x, y + 0.13, z + 0.189, 0.044, 0.14, 0.037)


def wheel(mesh, side, z):
    # A stepped 12-sided tread with three progressively inset hub rings.
    y = -0.38
    for i in range(12):
        angle = tau * i / 12
        h, d = 0.45 * cos(angle), 0.45 * sin(angle)
        dw, dh = 0.12 * sin(angle), 0.12 * cos(angle)
        mesh.panel(
            "rubber",
            (0.97 * side - 0.21, y + h + dw, z + d - dh),
            (0.42, 0, 0),
            (0, -2 * dw, 2 * dh),
            0.84 + 0.14 * cos(angle),
        )
    for thickness, width in ((0.878, 0.42), (0.76, 0.64), (0.59, 0.82), (0.36, 0.9)):
        mesh.panel(
            "rubber",
            (side * 1.18, y - thickness / 2, z - width / 2),
            (0, 0, width),
            (0, thickness, 0),
            0.9,
        )
    for diameter, colour, offset in (
        (0.56, "deck", 1.20),
        (0.375, "marine", 1.23),
        (0.18, "flame", 1.26),
    ):
        for dy, dz in ((1, 0.5), (0.75, 0.75), (0.5, 1)):
            mesh.patch(colour, side * offset, y + diameter * dy / 2, z, 0.046, diameter * dz)
            mesh.panel(
                colour,
                (side * (offset + 0.023), y - diameter * dy / 2, z - diameter * dz / 2),
                (0, 0, diameter * dz),
                (0, diameter * dy, 0),
                0.93,
            )


def rover(mesh):
    # Same body origin and axle spacing as the playable vehicle.
    mesh.patch("shale", -0.11, -0.833, 0.16, 2.42, 3.8, 0.67)
    mesh.patch("rubber", 0, -0.828, 0, 2.16, 3.29, 0.74)
    mesh.box("rubber", 0, -0.29, 0, 1.63, 0.37, 3.54)
    mesh.box("flame", 0, 0.01, 0, 1.83, 0.43, 3.3)
    mesh.box("flame", 0, 0.31, -1.2, 1.76, 0.36, 0.95)
    mesh.box("flame", 0, 0.33, 1.14, 1.8, 0.47, 1.06)
    mesh.box("glass", 0, 0.73, 0, 1.54, 0.9, 1.54)
    mesh.box("flame", 0, 1.26, 0, 1.84, 0.17, 1.86)
    mesh.box("porcelain", 0, 1.39, 0, 1.54, 0.12, 1.46)
    mesh.box("marine", 0, 1.5, -0.4, 1.16, 0.11, 0.21)
    mesh.box("marine", 0.66, 1.98, 0.49, 0.05, 1.3, 0.05)
    mesh.box("flame", 0.66, 2.64, 0.49, 0.09, 0.1, 0.09)
    for end in (-1, 1):
        mesh.box("marine", 0, -0.25, end * 1.77, 1.86, 0.19, 0.16)
    for side in (-1, 1):
        mesh.box("marine", side * 0.79, 0.75, 0, 0.105, 1, 0.13)
        mesh.box("porcelain", side * 0.82, 0.36, 0, 0.08, 0.11, 1.62)
        mesh.box("flame", side * 0.99, 0.16, 0, 0.42, 0.15, 3.42)
        mesh.box("marine", side * 0.86, 0.46, 0.39, 0.07, 0.07, 0.2)
        for end in (-1, 1):
            mesh.box("flame", side * 0.79, 0.76, end * 0.79, 0.14, 0.95, 0.14)
            mesh.box("porcelain", side * 0.35, 0.56, end * 1.18, 0.16, 0.07, 0.87)
            mesh.box("gold", side * 0.71, 0.1, end * 1.66, 0.25, 0.15, 0.09)
        for z in (-1.25, 0, 1.25):
            wheel(mesh, side, z)
