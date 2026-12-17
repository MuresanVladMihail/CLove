"""Local spill and grazing reflections for oilcloth, oxidised steel and wet enamel."""

from math import exp
from random import Random

from mathutils import Vector

from bake import LUMINOUS, WHITE, shade
from weather import color

COOL = color("94C2DC")
SKYLIGHT = Vector((-0.58, 0.78, 0.23)).normalized()
METAL = {"iron", "nickel", "brass", "black", "steel", "enamel", "ochre", "orange", "olive", "oxide"}
EQUIPMENT = {"porter", "riveter_fire", "riveter"}


def wet_steel(name, mat, n, p, tree, lamps):
    if mat in LUMINOUS:
        return WHITE
    base = shade(name, mat, n, p, tree, ())
    sky = max(0, n.dot(SKYLIGHT))
    cold = base * Vector((0.77, 0.88, 0.97))
    if mat in METAL:
        # Pale edges on upward facing chamfers. An oilcloth hose stays matte.
        cold += COOL * (sky**8 * 0.8)
        cold += WHITE * (max(0, n.y) ** 12 * 0.26)
    if name in EQUIPMENT:
        cold *= 0.87 + 0.15 * max(0, n.y)
    for position, hue, radius in lamps:
        delta = Vector(position) - p
        facing = max(0.13, n.dot(delta.normalized()))
        cold += hue * (facing * exp(-delta.length_squared / (radius * radius)))
    return cold


def salt_chips(part, seed, scale):
    """Thin metal showing through at folds. The lee side keeps its paint."""
    rng = Random(seed)
    for mat, points, tints in part.faces.copy():
        if mat not in METAL or len(points) < 4 or tints:
            continue
        a, b = max(zip(points, points[1:] + points[:1]), key=lambda edge: (edge[0] - edge[1]).length)
        axis = b - a
        if axis.length < scale * 0.46:
            continue
        edge = axis.normalized()
        center = sum(points, Vector()) / len(points)
        normal = edge.cross(center - a).normalized()
        if normal.y < -0.24 or rng.random() > 0.64:
            continue
        across = normal.cross(edge)
        width = min((center - a).dot(across) * 0.46, scale * 0.021)
        if width < 0.0004:
            continue
        lift = normal * max(0.000044, scale * 0.0011)
        if normal.y > 0.18:
            # Thin wet rim on the exposed upper edge.
            origin = a + axis * 0.104 + lift
            end = b - axis * 0.11 + lift
            tone = COOL * rng.uniform(0.36, 1.14)
            part.face(
                "frost", [origin, end, end + across * width * 0.42], [tone * 0.54, tone, tone * 0.31]
            )
        wear = rng.choice(("patina", "steel", "rust", "nickel"))
        pivot = rng.uniform(0.15, 0.83)
        for k in range(rng.randint(2, 5)):
            length = rng.uniform(0.016, 0.14)
            at = (
                a
                + axis * (pivot + rng.uniform(-0.082, 0.04))
                + across * width * rng.uniform(0.1, 2.1)
                + lift
            )
            part.face(
                wear, [at, at + edge * (scale * length), at + across * width * rng.uniform(0.44, 1.17)]
            )


def weather(parts):
    for seed, part in enumerate(parts):
        if part.model in EQUIPMENT:
            salt_chips(part, seed, 0.057 if part.model.startswith("riveter") else 0.19)
        elif part.model == "yard" and part.name.startswith(("Cargo", "07", "Gantry", "Tide sensor")):
            salt_chips(part, seed, 0.37)
