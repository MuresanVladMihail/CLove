"""Playable yard. The rehearsal camera sets the prevailing light direction only."""

from forms import Part
from bake import RUST
from riveter import MUZZLE
from storm.dock import dock
from storm.drainage import wet_deck
from storm.exposure import weather
from storm.loader import loader
from storm.mirror import runoff
from coastline import vault, flora, ground, water, rain, headlands
from toolshed import weapons


def lift(scene):
    m = Part("yard", "Lift • deck and signal guides")
    x, _, z = scene["lift"]["foot"]
    m.panel("iron", (x, 0.022, z), (2.38, 0.048, 2.4), 0.02)
    for s in (-1, 1):
        rail = x + 1.12 * s
        m.panel("steel", (rail, 2.98, z - 1.21), (0.18, 5.96, 0.28), 0.035)
        m.panel("amber", (rail, 3, z - 1.05), (0.028, 5.85, 0.049))
        for i in range(5):
            m.panel("lamp", (rail - s * 0.12, 0.052, z - 0.8 + 0.42 * i), (0.108, 0.017, 0.24))
    m.panel("black", (x, 4.27, z - 1.18), (1.72, 0.72, 0.24), 0.03)
    for i in range(2):
        for sign in (-1, 1):
            start = (x, 4.29 + i * 0.21, z - 1.05)
            m.stripe("lamp", start, (x + 0.34 * sign, start[1] - 0.18, start[2]), 0.081)
    for i in range(9):
        m.panel("steel", (1.71 + 1.6 * i, 5.924, -10.9), (1.56, 0.03, 11.93))
    return m


def yard(scene, frame):
    camera = frame["camera"]
    boxes = [b for b in scene["boxes"] if b["kind"] in ("cover", "wall")]
    edges = [(-6, -18, 4, 9.5), (-4, -14, 2.7, 5.5), (-12, -25, 4, 9), (-5, -28, 3, 13)]
    edges += [(16, z, 3.8, h) for z, h in [(0, 9), (5, 7), (11, 12), (18, 8), (23, 11), (30, 5)]]
    edges += [(x, 35, 4, 7) for x in (-6, 0, 7, 13)]
    parts = [
        vault(camera),
        water(),
        *rain(),
        *headlands("yard", camera, edges),
        flora("yard", 12, 32),
        ground("yard", (-20, 35, 18), boxes),
        *wet_deck(boxes),
        *dock(boxes),
        lift(scene),
    ]
    # Only static structures may contribute to a baked reflection.
    parts.append(runoff(parts, {"camera": camera, "draws": []}))
    parts.extend(loader())
    parts.extend(weapons())
    weather(parts)
    lamps = {
        "porter": [((-0.017, 0.551, 0.618), RUST * 2.7, 0.164)],
        "riveter_fire": [(MUZZLE, RUST * 3.52, 0.332)],
        "yard": [((1.85, 5.55, -4.3), RUST * 1.9, 1.77)],
    }
    return parts, lamps, frame
