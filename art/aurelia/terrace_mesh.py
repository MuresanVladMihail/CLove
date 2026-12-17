"""Small orthogonal panels. UV length follows geometry, including rotated faces."""

from collections import defaultdict
from math import dist
from random import Random

from PIL import Image, ImageDraw


def textures(palette):
    """Paint broad stepped islands of colour. No per-pixel noise."""
    rng = Random(107)
    images = {}
    stone = {"sandstone", "ochre", "shale"}
    grass = {"meadow", "fern", "sand", "wash"}
    waves = {"reef", "lagoon", "channel", "ocean", "foam"}
    for key, shades in palette["materials"].items():
        size = 128 if key in stone | grass | waves else 32
        image = Image.new("RGB", (size, size), shades[2])
        paint = ImageDraw.Draw(image)
        density = 18 if size == 128 else 5
        for i in range(density):
            colour = shades[(i + 3) % len(shades)]
            x, y = rng.randrange(size), rng.randrange(size)
            if key in stone:
                width, height = rng.randint(8, 42), rng.randint(1, 5)
            elif key in waves:
                width, height = rng.randint(5, 25), rng.randint(1, 2)
            elif key in grass:
                width, height = rng.randint(10, 25), rng.randint(3, 10)
            else:
                width, height = rng.randint(2, 8), 1
            for side in (-size, 0):
                for top in (-size, 0):
                    u, v = x + side, y + top
                    paint.rectangle((u, v, u + width, v + height - 1), fill=colour)
                    if height > 2:
                        paint.rectangle(
                            (u + 4, v + height, u + width - 2, v + height + height // 2),
                            fill=colour,
                        )
        images[key] = image
    return images


class Mesh:
    def __init__(self, images, density):
        self.batches = defaultdict(list)
        self.repeats = {name: density / image.width for name, image in images.items()}

    def panel(self, material, origin, across, up, tone=1.0, occlusion=1.0):
        """Two orthogonal edge vectors. Occlusion darkens the lower two corners."""
        x, y, z = origin
        u = dist(across, (0, 0, 0)) * self.repeats[material]
        v = dist(up, (0, 0, 0)) * self.repeats[material]
        s = ((x + z) * self.repeats[material]) % 1
        t = ((y + z) * self.repeats[material]) % 1
        vertices = self.batches[material]
        for a, b in ((0, 0), (1, 0), (1, 1), (0, 0), (1, 1), (0, 1)):
            xyz = tuple(o + a * w + b * h for o, w, h in zip(origin, across, up))
            value = round(255 * tone * (1 if b else occlusion))
            vertices.append((*xyz, s + a * u, t + b * v, value, value, value, 255))

    def patch(self, material, x, y, z, width, depth, tone=1):
        self.panel(material, (x - width / 2, y, z - depth / 2), (width, 0, 0), (0, 0, depth), tone)

    def box(self, material, x, y, z, width, height, depth, tone=1, ao=0.94):
        x0, y0, z0 = x - width / 2, y - height / 2, z - depth / 2
        w, h, d = (width, 0, 0), (0, height, 0), (0, 0, depth)
        self.panel(material, (x0, y0 + height, z0), w, d, tone)
        self.panel(material, (x0, y0, z0), w, d, 0.58 * tone)
        self.panel(material, (x0, y0, z0), w, h, 0.72 * tone, ao)
        self.panel(material, (x0, y0, z0 + depth), w, h, 0.93 * tone, ao)
        self.panel(material, (x0, y0, z0), d, h, 0.67 * tone, ao)
        self.panel(material, (x0 + width, y0, z0), d, h, 0.93 * tone, ao)
