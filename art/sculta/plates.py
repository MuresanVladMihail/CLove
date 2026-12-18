"""Parametric Sculta assemblies. Game coordinates are metres, Y up, +Z to the reader."""

from random import Random


def numbers(values):
    return ",".join(f"{value:.6f}" for value in values)


class Assembly:
    def __init__(self, name, palette, seed):
        self.name = name
        self.lines = []
        self.palette = palette["materials"]
        self.rng = Random(seed)

    def add(self, shape, mat, at, tilt=0, roll=0, spin=0):
        x, y, z = at
        rgb = bytes.fromhex(self.palette[mat][2][1:])
        tint = numbers([n / 255 for n in rgb])
        line = f'{self.name}__{len(self.lines)} = {shape} | mat("{mat}",color=({tint}))'
        if tilt or roll or spin:
            line += f" | rot({numbers((tilt,-roll,spin))})"
        self.lines.append(line + f" | move({numbers((x,-z,y))})")

    def plate(self, mat, at, size, bevel=0, **angles):
        width, height, depth = size
        shape = f"box({numbers((width,depth,height))})"
        if bevel:
            shape += f" | bevel(all,{bevel})"
        self.add(shape, mat, at, **angles)

    def cable(self, points, radius, mat="rubber"):
        knots = ",".join(f"({numbers((x,-z,y))})" for x, y, z in points)
        self.add(f"tube([{knots}],r={radius})", mat, (0, 0, 0))

    def rust(self, at, width, length, count):
        """Streaks start in a shared seam and break up nearer the ground."""
        x, y, z = at
        rng = self.rng
        for i in range(count):
            u = x + rng.uniform(-0.49, 0.49) * width
            w = width * rng.uniform(0.018, 0.107)
            h = length * rng.uniform(0.15, 0.98)
            mat = rng.choice(("rust", "patina", "oxide", "brass"))
            depth = z + 0.0004 * (i % 5)
            self.plate(mat, (u, y - h * 0.17, depth), (w, h * 0.34, 0.004))
            self.plate(
                "rust", (u - w * 0.18, y - h * 0.65, depth), (w * 0.21, h * 0.69, 0.004)
            )

    def scar(self, at, width, height, count):
        x, y, z = at
        rng = self.rng
        for i in range(count):
            u = x + rng.uniform(-0.45, 0.45) * width
            h = y + rng.uniform(-0.46, 0.46) * height
            metal = rng.choice(("brass", "patina", "nickel", "rust", "iron"))
            size = rng.uniform(0.036, 0.18) * width
            self.plate(
                metal,
                (u, h, z + i * 0.00009),
                (size, size * 0.27, 0.004),
                roll=rng.uniform(-22, 19),
            )
