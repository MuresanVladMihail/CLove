"""Second, isolated coastal study. Same camera, rig sockets and impact frame."""

from bake import RUST
from storm.exposure import wet_steel, weather
from forms import Part
from storm.drainage import wet_deck
from storm.dock import dock
from storm.mirror import runoff
from storm.loader import loader
from riveter import MUZZLE
from storm.pneumatic import riveter
from storm.atmosphere import sky, surf, rain
from storm.headland import crags, cableway


def squall(frame, boxes):
    camera = frame["camera"]
    dome = Part("sky", "Horizon")
    dome.panel("frost", (0, 0, 0), (203, 203, 203))
    parts = [
        dome,
        sky(camera),
        surf(camera),
        rain(camera),
        crags(camera),
        cableway(camera),
        *wet_deck(boxes),
        *dock(boxes),
    ]
    parts.extend(loader())
    parts.extend(riveter())

    lamps = {
        "porter": [((-0.017, 0.551, 0.618), RUST * 2.7, 0.164)],
        "riveter_fire": [(MUZZLE, RUST * 3.52, 0.332)],
        "yard": [((1.85, 5.55, -4.3), RUST * 1.9, 1.77)],
    }
    parts.append(runoff(parts, frame))
    weather(parts)
    return parts, lamps, wet_steel
