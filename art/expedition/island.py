"""Playable coast and hangar, anchored to the Wave 1 document."""

from math import atan2
from coastline import flora, ground, headlands, rain, vault, water
from fleet import beacon, contact, crate, patrol, rover
from riveter import impacts
from station import station
from storm.drainage import wet_deck
from storm.exposure import salt_chips
from storm.mirror import runoff
from toolshed import induction
from tidelife import cycles
from weather import color


def placement(doc):
    draws = []

    def add(model, p, yaw=0):
        draws.append([model, *p, yaw, 0, 1, 0])

    for name in ("island", "station", "ocean", "rain0"):
        add(name, [0, 0, 0])
    for entity in doc["entities"]:
        x, y, z = entity["position"]
        kind = entity["prefab"]
        q = entity.get("rotation", [0, 0, 0, 1])
        yaw = -2 * atan2(q[1], q[3])
        if kind == "player":
            camera = [x, y + 0.78, z, yaw, entity["props"]["pitch_rad"]]
        elif kind in ("rover", "cargo"):
            add(kind, [x, y, z], yaw)
        elif kind == "beacon":
            add("offline", [x, y, z])
        elif kind == "patrol":
            add("bot", [x, 1.13, z], yaw)
            for s in (-1, 1):
                add("leg", [x + 0.36 * s, 0.91, z], yaw)
    return {"draws": draws, "camera": camera}


def island(doc, reference):
    walls = [e for e in doc["entities"] if e["prefab"] == "wall"]
    boxes = [
        {"p": w["position"], "half": w["props"]["half_extents"]}
        for w in walls
        if w["name"].startswith(("Entrance", "Facade", "Hangar", "West wall", "Tower"))
    ]
    edges = [
        (w["position"][0], w["position"][2], w["props"]["half_extents"][0], 9)
        for w in walls
        if w["name"].startswith("Bluff")
    ]
    edges += [
        (22, z, 5, h)
        for z, h in [(-34, 13), (-25, 11), (-15, 17), (-7, 9), (0, 14), (11, 11), (20, 13), (32, 8)]
    ]
    edges += [(x, z, 5, h) for x, h in [(-5, 9), (1, 12), (8, 7), (14, 11)] for z in (-42, 39)]
    camera = reference["camera"]
    sky_camera = list(camera)
    sky_camera[3] += 0.36
    parts = [
        vault(sky_camera),
        water(),
        *rain(),
        *cycles(),
        *headlands("island", camera, edges),
        ground("island", (-41, 38, 21), boxes),
        flora("island", -37, 33),
        *station(walls),
    ]
    apron = wet_deck(boxes)
    # Use only the building shell for the damp reflections. The loose boxes
    # and vehicles have independent rigid-body transforms.
    shore = runoff(parts, {"camera": camera, "draws": []})
    for obj in [*apron, shore]:
        obj.model = "island"
        parts.append(obj)
    parts.extend(
        [
            rover(),
            crate(),
            *patrol(),
            contact("contact", 0.684, 0.57),
            contact("roverShadow", 1.56, 2.18),
            beacon("offline", "amber"),
            beacon("online", "cyan"),
            induction("scanner"),
            impacts()[0],
        ]
    )
    for i, part in enumerate(parts):
        if part.model in ("station", "scanner", "bot"):
            salt_chips(part, i, 0.37 if part.model == "station" else 0.123)
    lamps = {
        "station": [
            ((5, 3.8, -3.9), color("FFC685") * 1.6, 1.7),
            ((10, 3.8, -3.9), color("FFC685") * 1.6, 1.7),
            ((2.5, 4.6, -10), color("92E5F0"), 2.12),
        ]
    }
    return parts, lamps, placement(doc)
