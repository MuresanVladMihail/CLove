"""Compare a frame drawn hidden (CLOVE_HIDDEN=1) with the same frame on screen.

    python3 -B tests/hidden/compare.py [--exact] hidden.png visible.png

tests/run_3d.sh uses it for a 3D frame, where shapes are not on whole pixels
and tests/hidden/main.fh's exact rule for 2D cannot apply. With --exact, which
run_3d.sh passes when the hidden run drew in the window's own framebuffer on
macOS or Linux, the frames must be identical: that is the very framebuffer a
visible run draws into (measured with Mesa: identical). Otherwise the hidden
frame was drawn offscreen, and the frames must be the same size and may differ
only on edges: macOS and Mesa draw a window upside down underneath, so a pixel
exactly on a triangle's edge can fall to the other triangle and multisamples
along an edge lie mirrored (the GL backend's screen, section 4 of
src/graphics/backend/gl/gl_backend.c). Those differences are
small and thin: on an 800x600 frame of tests/models, 0.2/255 on average on
macOS and 0.003/255 with Mesa. A missing depth buffer, a frame upside down, a
wrong size or a lost draw moves the average by whole levels.
"""

import sys

from PIL import Image, ImageChops, ImageStat

MAX_MEAN_DELTA = 0.5  # per channel, out of 255, for a frame drawn offscreen


def main(argv):
    exact = argv[:1] == ["--exact"]
    hidden_path, visible_path = argv[1:] if exact else argv
    with Image.open(hidden_path) as hidden, Image.open(visible_path) as visible:
        assert hidden.size == visible.size, (hidden.size, visible.size)
        diff = ImageChops.difference(hidden.convert("RGBA"), visible.convert("RGBA"))
    if exact:
        assert diff.getbbox() is None, f"the frames differ within {diff.getbbox()}"
        print("Hidden and visible 3D frame: identical")
        return
    mean = max(ImageStat.Stat(diff.convert("RGB")).mean)
    print(f"Hidden and visible 3D frame: {mean:.3f}/255 apart on average (at most {MAX_MEAN_DELTA})")
    assert mean <= MAX_MEAN_DELTA, mean


if __name__ == "__main__":
    main(sys.argv[1:])
