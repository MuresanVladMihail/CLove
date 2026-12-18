"""Probe the terrace checks on small embedded PNGs and interleaved GLB vertices."""

from pathlib import Path
import sys
import tempfile
import unittest

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
from check_art import inspect, read_glb

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "art/aurelia"))
from export import export

ROCK = ["#AA8866", "#BB9977", "#CCAA88", "#DDCC99"]
PALETTE = {"version": 1, "texelsPerMeter": 16, "materials": {"rock": ROCK}}
# One metre in X, one metre along a slope. UVs repeat and mirror the 8x4 texture.
UV = ((0, 0), (2, 0), (0, -4))


def sample(tones=ROCK, coords=UV):
    image = Image.new("RGBA", (8, 4))
    for i, tone in enumerate(tones):
        image.putpixel((i, 0), tuple(bytes.fromhex(tone[1:])) + (255,))
    positions = ((0, 0, 0), (1, 0, 0), (0, 0.6, 0.8))
    vertices = [(*p, *uv, 255, 255, 255, 255) for p, uv in zip(positions, coords)]
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        export(folder, {"cliff": {"rock": vertices}}, {"rock": image})
        glb, binary = read_glb(folder / "aurelia.glb")
    glb["samplers"] = [{"magFilter": 9728, "minFilter": 9986}]
    glb["textures"][0]["sampler"] = 0
    return glb, binary


class ArtGate(unittest.TestCase):
    def test_correct_density_and_transparent_cutout(self):
        self.assertEqual(inspect(*sample(), PALETTE), (1, 1))

    def test_rejects_bad_embedded_pixels(self):
        cases = [
            (ROCK + ["#112233", "#334455", "#556677"], "exceeds"),
            (ROCK[:3], "fewer"),
            (ROCK[:3] + ["#ABABAB"], "unlisted"),
        ]
        for tones, error in cases:
            with self.subTest(tones=tones), self.assertRaisesRegex(ValueError, error):
                inspect(*sample(tones), PALETTE)

    def test_rejects_wrong_scale_and_equal_area_stretch(self):
        for coords in (((0, 0), (1, 0), (0, -2)), ((0, 0), (4, 0), (0, -2))):
            with self.subTest(coords=coords), self.assertRaisesRegex(
                ValueError, "cliff/rock.*texels/m"
            ):
                inspect(*sample(coords=coords), PALETTE)

    def test_rejects_collapsed_mapping(self):
        with self.assertRaisesRegex(ValueError, "collapsed"):
            inspect(*sample(coords=((0, 0), (1, 0), (2, 0))), PALETTE)

    def test_rejects_incorrect_filter(self):
        for field in ("minFilter", "magFilter"):
            glb, binary = sample()
            glb["samplers"][0][field] = 9729
            with self.subTest(field=field), self.assertRaisesRegex(ValueError, "mipmapped"):
                inspect(glb, binary, PALETTE)

    def test_rejects_default_filter(self):
        glb, binary = sample()
        del glb["textures"][0]["sampler"]
        with self.assertRaisesRegex(ValueError, "rock.*sampler"):
            inspect(glb, binary, PALETTE)

    def test_rejects_missing_uv_data(self):
        glb, binary = sample()
        glb["accessors"][1]["count"] -= 1
        with self.assertRaisesRegex(ValueError, "cliff/rock.*vertex counts"):
            inspect(glb, binary, PALETTE)

    def test_rejects_palette_drift(self):
        glb, binary = sample()
        with self.assertRaisesRegex(ValueError, "texelsPerMeter"):
            inspect(glb, binary, dict(PALETTE, texelsPerMeter=32))
        with self.assertRaisesRegex(ValueError, "duplicate"):
            inspect(glb, binary, dict(PALETTE, materials={"rock": ROCK + [ROCK[0]]}))


if __name__ == "__main__":
    unittest.main()
