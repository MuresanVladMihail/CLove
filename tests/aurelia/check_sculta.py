"""Exercise the raw Sculta GLB and its textured counterpart in a disposable scene."""

import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from compare import compare_samples, sample

ROOT = Path(__file__).resolve().parents[2]
KIT = ROOT / "art/sculta"
sys.path.insert(0, str(KIT))
from bake import convert, indices, project, read_glb, transform, unit

# Nothing on screen unless the caller asks: CLOVE_HIDDEN=0 shows the window.
os.environ.setdefault("CLOVE_HIDDEN", "1")


def check_projection():
    # The hauler roof has a centre-crossing diagonal. Changing normalization
    # or dot-product order can shift the texture seam by one float bit.
    roof = ((-0.8, 1.3, 2.8), (0.8, 1.3, -2.8), (-0.8, 1.3, -2.8))
    left, right, corner = project(roof, 0.5, "iron")
    assert left[4] == right[4] == 0.0
    assert left[3] == -right[3] and corner[4] > 0
    for scale in (1e-200, 1e200):
        assert unit((0, scale, 0)) == (0, 1, 0)
    try:
        list(project((roof[0], roof[0], roof[2]), 0.5, "iron"))
    except ValueError as error:
        assert str(error) == "Degenerate face"
    else:
        raise AssertionError("A zero-length edge was accepted")


def check(binary, folder):
    check_projection()
    # Repeated exports carry glTF instance transforms. Check scale before
    # rotation and translation, with a vector that is off the rotation axis.
    node = {"scale": [2, 3, 4], "rotation": [0, 1, 0, 0], "translation": [1, 2, -1]}
    assert transform((1, 2, 3), node) == (-1, 8, -13)
    for name in ("config.fh", "main.fh", "flange.glb"):
        shutil.copyfile(KIT / name, folder / name)
    source = folder / "flange.glb"
    glb, data = read_glb(source)
    (model,) = glb["meshes"]
    (part,) = model["primitives"]
    bounds = glb["accessors"][part["attributes"]["POSITION"]]
    assert bounds["min"] == [-2, -0.2, -1] and bounds["max"] == [2, 0.2, 1]
    assert len(indices(glb, data, part, bounds["count"])) == 672 * 3
    assert convert(source, folder / "coated.glb") == (1, 672)
    for count in (0, 1):
        try:
            indices(glb, data, part, count)
        except ValueError:
            continue
        raise AssertionError("Invalid vertex index was accepted")
    assert source.read_bytes() == (KIT / "flange.glb").read_bytes()
    shot = folder / "preview.png"
    env = dict(os.environ, CLOVE_SCREENSHOT=str(shot), CLOVE_SCREENSHOT_FRAME="4")
    subprocess.run([binary], cwd=folder, env=env, check=True, timeout=30)
    compare_samples("Sculta", sample(KIT / "CLove.png"), sample(shot))


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        check(Path(sys.argv[1]).resolve(), Path(tmp))
