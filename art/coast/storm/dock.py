"""Freight seals, ceramic insulators, exposed conduit and leak stains."""

from random import Random

from mathutils import Vector

from forms import Part, RIGHT, FRONT, UP
from terminal import cargo, wall, relay


def freight(box):
    m = cargo(box)
    x, h, z = box["p"]
    w, _, d = box["half"]
    rng = Random(601)
    front = Vector((x, h, z + d + 0.072))
    for sign in (-1, 1):
        rail = front + RIGHT * sign * (w - 0.144)
        for k in range(3):
            y = (k - 1) * 0.52
            m.panel("steel", rail + UP * y, (0.104, 0.263, 0.077), 0.018)
            m.panel("ochre", rail + UP * y + FRONT * 0.042, (0.086, 0.118, 0.016))
        m.tube("nickel", rail - UP * 0.571, rail + UP * 0.571, 0.017)
        for k in range(6):
            p = front + UP * 0.365 + RIGHT * (k * 0.071 + 0.22) * sign
            m.stripe("chalk", p, p + UP * 0.118 + RIGHT * 0.067, 0.032)
        for k in range(34):
            p = (
                front
                - FRONT * 0.051
                + RIGHT * rng.uniform(0.31, 1.14) * sign
                + UP * rng.uniform(0.17, 0.409)
            )
            m.face("rust", [p, p + RIGHT * rng.uniform(0.011, 0.04), p - UP * rng.uniform(0.04, 0.56)])
    flank = Vector((x + w + 0.084, h, z + 0.39))
    m.panel("black", flank, (0.103, 1.38, 0.13), 0.017)
    for k in range(6):
        loc = flank + UP * (k * 0.204 - 0.502)
        m.panel("oxide", loc + RIGHT * 0.042, (0.073, 0.115, 0.115), 0.012)
        m.tube("brass", loc + RIGHT * 0.07, loc + RIGHT * 0.088, 0.034, 6)
    badge = flank + UP * 0.42 + RIGHT * 0.065
    m.panel("black", badge, (0.105, 0.157, 0.259), 0.023)
    m.panel("amber", badge + RIGHT * 0.055, (0.014, 0.042, 0.163))
    m.panel("steel", flank + UP * 0.28, (0.128, 0.027, 0.29))
    m.cable(
        "black",
        [
            flank + UP * 0.411,
            flank + UP * 0.29 + FRONT * 0.212,
            flank - UP * 0.377 + FRONT * 0.193,
            flank - UP * 0.563,
        ],
        0.021,
    )
    for i in range(7):
        a = flank - FRONT * (0.13 + i * 0.08) + UP * 0.39
        m.stripe("ochre", a, a - FRONT * 0.063 + UP * 0.131, 0.046, RIGHT)
    return m


def gantry():
    m = Part("yard", "Gantry • cable tray and emergency luminaire")
    # The short cantilever above the entrance carries the storm beacon.
    bracket = Vector((1.217, 4.657, -4.58))
    tip = bracket - RIGHT * 1.6
    m.tube("iron", bracket, tip, 0.11, 8)
    m.tube("steel", bracket + UP * 0.74, tip, 0.052, 6)
    m.panel("iron", tip, (0.514, 0.421, 0.3), 0.05)
    m.panel("alarm", tip + FRONT * 0.158, (0.349, 0.15, 0.046), 0.014)
    for k in range(3):
        m.panel("black", tip + FRONT * 0.19 + RIGHT * (k - 1) * 0.099, (0.013, 0.177, 0.019))
    for k in range(4):
        x = 0.32 - k * 0.201
        low = 0.82 + 0.48 * k
        top = Vector((x, 4.31, -4.87))
        m.cable(
            "iron",
            [
                top + RIGHT * 1.1,
                top + RIGHT * 0.122,
                top - UP * 0.168,
                top - UP * low,
                top - UP * (low + 0.12) + RIGHT * 0.135,
                top - UP * (low + 0.12) + RIGHT * 1.05,
            ],
            0.068,
            9,
        )
        for h in (0.28, 0.55):
            p = top - UP * h
            m.tube("patina", p, p - UP * 0.055, 0.083, 8)
    for x in (1.319, 3.911):
        for i in range(8):
            point = Vector((x, 2.911 + i * 0.21, -4.501))
            m.panel("black", point, (0.135, 0.098, 0.119), 0.015)
            m.tube("nickel", point, point + FRONT * 0.074, 0.027, 6)
    return m


def dock(boxes):
    pieces = [relay(), gantry()]
    for box in boxes:
        pieces.append(wall(box) if box["kind"] == "wall" else freight(box))
    return pieces
