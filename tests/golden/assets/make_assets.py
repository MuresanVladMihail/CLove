"""Writes the four small PNGs the golden scenes load, one per channel count.

CLove uploads a PNG with the channels it has: 1 channel is an alpha mask
(white, alpha = grey), 2 is grey + alpha, 3 is RGB and 4 is RGBA
(graphics_Image_refresh() in src/graphics/image.c). Each takes a different
texture format, and on Metal 1 and 2 need a swizzle, so the scenes draw all
four. The files are committed; this script only says how they were made:

    python3 -B tests/golden/assets/make_assets.py

It needs Pillow and is not run by the harness.
"""
import os

from PIL import Image

SIZE = 16
HERE = os.path.dirname(os.path.abspath(__file__))


def ramp(x, y):
    """0..255 across the diagonal, so filtering shows in every direction."""
    return (x + y) * 255 // (2 * (SIZE - 1))


def checker(x, y):
    return 255 if (x // 4 + y // 4) % 2 == 0 else 64


def main():
    grey = Image.new("L", (SIZE, SIZE))
    grey_alpha = Image.new("LA", (SIZE, SIZE))
    rgb = Image.new("RGB", (SIZE, SIZE))
    rgba = Image.new("RGBA", (SIZE, SIZE))
    for y in range(SIZE):
        for x in range(SIZE):
            grey.putpixel((x, y), ramp(x, y))
            grey_alpha.putpixel((x, y), (checker(x, y), ramp(x, y)))
            rgb.putpixel((x, y), (x * 16, y * 16, checker(x, y)))
            rgba.putpixel((x, y), (255 - x * 16, checker(x, y), y * 16, ramp(x, y)))
    grey.save(os.path.join(HERE, "grey.png"))
    grey_alpha.save(os.path.join(HERE, "grey_alpha.png"))
    rgb.save(os.path.join(HERE, "rgb.png"))
    rgba.save(os.path.join(HERE, "rgba.png"))


if __name__ == "__main__":
    main()
