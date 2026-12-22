#!/usr/bin/env python3
"""Writes tests/fh/assets/variable.ttf:
a variable font made only for the tests, all of it drawn here from rectangles.

    python3 -B tests/make_variable_font.py

1000 units to the em, ascender 800, descender -200. Four axes:

    wght 100 / 400 / 900    lowest / default / highest
    wdth  75 / 100 / 125
    opsz   6 /  12 /  72
    HGHT   0 /   0 / 100    an axis of the font's own

and the characters, each a rectangle that one axis changes:

    I  a stem 100 wide: 50 at wght 100, 500 at 900; its advance, 200, follows
    W  400 wide, 200 at wdth 75, 600 at 125; its advance, 500, follows
    O  200 high, 700 at opsz 72
    H  200 high, 700 at HGHT 100
    B  600 wide, 3000 at wght 900: far past the bounding box in `head`

At wght 900 the font's ascender is 200 higher (MVAR).
"""
import struct
from pathlib import Path

HERE = Path(__file__).resolve().parent
TARGET = HERE / 'fh/assets/variable.ttf'

UPEM, ASCENT, DESCENT = 1000, 800, -200
WGHT, WDTH, OPSZ, HGHT = range(4)
AXES = [(b'wght', 100, 400, 900), (b'wdth', 75, 100, 125), (b'opsz', 6, 12, 72),
        (b'HGHT', 0, 0, 100)]

# character, advance, (x0, y0, x1, y1) or None, and for each end of an axis
# what it adds to (x1, y1, advance).
GLYPHS = [
    (None, 500, (50, 0, 450, 700), []),
    (' ', 300, None, []),
    ('B', 700, (0, 0, 600, 700), [(WGHT, 1, 2400, 0, 2400)]),
    ('H', 500, (50, 0, 450, 200), [(HGHT, 1, 0, 500, 0)]),
    ('I', 200, (50, 0, 150, 700), [(WGHT, -1, -50, 0, -50), (WGHT, 1, 400, 0, 400)]),
    ('O', 500, (50, 0, 450, 200), [(OPSZ, 1, 0, 500, 0)]),
    ('W', 500, (50, 0, 450, 700), [(WDTH, -1, -200, 0, -200), (WDTH, 1, 200, 0, 200)]),
]


def f2dot14(value):
    return round(value * (1 << 14))


def fixed(value):
    return round(value * (1 << 16))


def even(data):
    return data + b'\0' * (len(data) % 2)


def outline(box):
    if box is None:
        return b''
    x0, y0, x1, y1 = box
    data = struct.pack('>5h', 1, x0, y0, x1, y1)
    data += struct.pack('>HH', 3, 0)                    # last point; no instructions
    data += b'\1' * 4                                   # four points on the curve
    data += struct.pack('>4h', x0, 0, x1 - x0, 0)       # clockwise from (x0, y0)
    data += struct.pack('>4h', y0, y1 - y0, 0, y0 - y1)
    return even(data)


def words(deltas):
    return struct.pack('>B%dh' % len(deltas), 0x40 | (len(deltas) - 1), *deltas)


def variations(changes):
    """One glyph's part of gvar. Its points: the rectangle's, clockwise from
    (x0, y0), and four phantom points, of which the second is the advance."""
    headers = data = b''
    for axis, end, x1, y1, advance in changes:
        deltas = b'\0' + words([0, 0, x1, x1, 0, advance, 0, 0])    # 0: every point
        deltas += words([0, y1, y1, 0, 0, 0, 0, 0])
        peak = [end if i == axis else 0 for i in range(len(AXES))]
        headers += struct.pack('>HH', len(deltas), 0xA000)          # own peak, own points
        headers += struct.pack('>%dh' % len(AXES), *map(f2dot14, peak))
        data += deltas
    if not changes:
        return b''
    return even(struct.pack('>HH', len(changes), 4 + len(headers)) + headers + data)


def joined(parts):
    """The parts one after another, and the offset of each and of the end."""
    offsets = [0]
    for part in parts:
        offsets.append(offsets[-1] + len(part))
    return b''.join(parts), offsets


def cmap():
    codes = [(ord(g[0]), i) for i, g in enumerate(GLYPHS) if g[0]] + [(0xFFFF, 0)]
    count = len(codes)
    power = 1 << (count.bit_length() - 1)
    table = struct.pack('>7H', 4, 16 + 8 * count, 0, 2 * count, 2 * power,
                        power.bit_length() - 1, 2 * (count - power))
    ends = struct.pack('>%dH' % count, *(c for c, _ in codes))
    deltas = struct.pack('>%dH' % count, *((i - c) & 0xFFFF for c, i in codes[:-1]), 1)
    table += ends + b'\0\0' + ends + deltas + b'\0\0' * count
    return struct.pack('>HHHHI', 0, 1, 3, 1, 12) + table


def fvar():
    data = struct.pack('>8H', 1, 0, 16, 2, len(AXES), 20, 0, 4 + 4 * len(AXES))
    for tag, low, default, high in AXES:
        data += tag + struct.pack('>iiiHH', fixed(low), fixed(default), fixed(high), 0, 1)
    return data


def gvar():
    data, offsets = joined([variations(g[3]) for g in GLYPHS])
    start = 20 + 4 * len(offsets)
    head = struct.pack('>HHHHIHHI', 1, 0, len(AXES), 0, start, len(GLYPHS), 1, start)
    return head + struct.pack('>%dI' % len(offsets), *offsets) + data


def mvar():
    """hasc, the ascender: 200 more at the highest weight."""
    regions = struct.pack('>HH', len(AXES), 1)
    for axis in range(len(AXES)):
        regions += struct.pack('>3h', 0, *([f2dot14(1)] * 2 if axis == WGHT else [0, 0]))
    deltas = struct.pack('>HHHHh', 1, 1, 1, 0, 200)
    store = struct.pack('>HIHI', 1, 12, 1, 12 + len(regions)) + regions + deltas
    return struct.pack('>HHHHHH', 1, 0, 0, 8, 1, 20) + b'hasc' + bytes(4) + store


def tables():
    glyf, offsets = joined([outline(g[2]) for g in GLYPHS])
    boxes = [g[2] for g in GLYPHS if g[2]]
    box = (min(b[0] for b in boxes), DESCENT, max(b[2] for b in boxes), ASCENT)
    head = struct.pack('>IIIIHHqq4hHHhhh', 0x10000, 0x10000, 0, 0x5F0F3CF5, 0, UPEM, 0, 0,
                       *box, 0, 8, 2, 1, 0)
    hhea = struct.pack('>IhhhHhhh', 0x10000, ASCENT, DESCENT, 0, max(g[1] for g in GLYPHS), 0,
                       0, box[2]) + struct.pack('>8hH', 1, 0, 0, 0, 0, 0, 0, 0, len(GLYPHS))
    text = 'CLove test font'.encode('utf-16-be')
    return {
        b'head': head,
        b'hhea': hhea,
        b'maxp': struct.pack('>I14H', 0x10000, len(GLYPHS), 4, 1, 0, 0, 2, *[0] * 8),
        b'hmtx': b''.join(struct.pack('>Hh', g[1], g[2][0] if g[2] else 0) for g in GLYPHS),
        b'cmap': cmap(),
        b'loca': struct.pack('>%dI' % len(offsets), *offsets),
        b'glyf': glyf,
        b'name': struct.pack('>9H', 0, 1, 18, 3, 1, 0x409, 1, len(text), 0) + text,
        b'post': struct.pack('>IIhhI4I', 0x30000, 0, -100, 50, 0, 0, 0, 0, 0),
        b'fvar': fvar(),
        b'gvar': gvar(),
        b'MVAR': mvar(),
    }


def checksum(data):
    data += b'\0' * (-len(data) % 4)
    return sum(struct.unpack('>%dI' % (len(data) // 4), data)) & 0xFFFFFFFF


def font():
    parts = sorted(tables().items())
    power = 1 << (len(parts).bit_length() - 1)
    directory = struct.pack('>IHHHH', 0x10000, len(parts), 16 * power, power.bit_length() - 1,
                            16 * (len(parts) - power))
    body = b''
    start = len(directory) + 16 * len(parts)
    for tag, data in parts:
        directory += tag + struct.pack('>III', checksum(data), start + len(body), len(data))
        body += data + b'\0' * (-len(data) % 4)
    return directory + body


if __name__ == '__main__':
    TARGET.write_bytes(font())
    print(TARGET, TARGET.stat().st_size, 'bytes')
