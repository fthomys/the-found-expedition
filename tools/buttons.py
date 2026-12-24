"""Put the button pictures side by side: the disc's and ours, for each controller.

    python tools/build.py --program
    python tools/buttons.py                 the disc played last, else the first in orig/
    python tools/buttons.py germany

The rows are what the game shows for each kind of controller, in the columns of the
game's own buttons as runtime/button_pictures.c swaps them, then every button picture
of the disc. Ours are made from the disc's by build/release/bin/button-sheet, with the
code the game uses. The results are build/buttons-all.png and build/buttons.png, and in
build/keys.png the keys and the mouse in each language; one that
another program holds open gets a number added to its name.
"""

import struct
import subprocess
import sys

from run import ROOT, take_version, write_png

CELL = 64           # each picture of 32 pixels twice as large
GAP = 8
GROUND = (128, 128, 128)

COLUMNS = ["a", "b", "x", "y", "black", "white", "l", "r", "start",
           "dpad_up", "dpad_down", "dpad_left", "dpad_right",
           "analog_left_none", "analog_left_updown", "analog_right_none", "analog_right_leftright"]
PLAYSTATION = {"a": "x", "b": "circle", "x": "square", "y": "triangle",
               "black": "l1", "white": "r1", "l": "l2", "r": "r2"}
# By place, as in runtime/button_pictures.c; there is no picture for black.
GAMECUBE = {"b": "x", "x": "b", "white": "z"}
NINTENDO = {"a": "b", "b": "a", "x": "y", "y": "x"}
OURS = {"black": 0, "white": 1, "l": 2, "r": 3}
# What each of ours is made from, as in runtime/button_art.h.
BASES = ["button_ps2_l1", "button_ps2_r1", "button_xbx_l", "button_xbx_r"]


def textures(folder):
    """{name: (width, height, ARGB rows from the top)} of the disc's palette textures."""
    arc = (folder / "textures.arc").read_bytes()
    at, = struct.unpack_from("<I", arc, 0)
    count, = struct.unpack_from("<I", arc, at)
    at += 4
    found = {}
    for _ in range(count):
        _, offset, size = struct.unpack_from("<III", arc, at)
        at = arc.index(b"\0", at + 12) + 9
        entry = arc[offset:offset + size]
        end = entry.index(b"\0", 4)
        name = entry[4:end].decode("latin-1")
        head = entry[end + 1:end + 21]
        if not name.startswith("button_") or head[0] != 0x8D:
            continue
        width, height = struct.unpack_from("<HH", head, 2)
        flags, levels = struct.unpack_from("<IH", head, 10)
        pixels = entry[end + 21:]
        indices = sum(max(1, width >> i) * max(1, height >> i) for i in range(levels if flags & 0x20 and levels else 1))
        palette = struct.unpack_from("<256I", pixels, indices)
        found[name] = (width, height, unswizzle(pixels, palette, width, height))
    return found


def unswizzle(pixels, palette, width, height):
    """Rows from the top: the disc keeps them from the bottom, swizzled."""
    x_mask = y_mask = 0
    bit = size = 1
    while size < width or size < height:
        if size < width:
            x_mask |= bit
            bit <<= 1
        if size < height:
            y_mask |= bit
            bit <<= 1
        size <<= 1
    rows, y_bits = [], 0
    for _ in range(height):
        row, x_bits = [], 0
        for _ in range(width):
            row.append(palette[pixels[x_bits | y_bits]])
            x_bits = (x_bits - x_mask) & x_mask
        rows.append(row)
        y_bits = (y_bits - y_mask) & y_mask
    return rows[::-1]


def free_name(path):
    """`path`, or the same with a number when another program holds it open."""
    for number in range(100):
        candidate = path if not number else path.with_name(f"{path.stem}-{number}{path.suffix}")
        try:
            with candidate.open("ab"):
                return candidate
        except OSError:
            continue
    return path


def program():
    return ROOT / "build" / "release" / "bin" / ("button-sheet.exe" if sys.platform == "win32" else "button-sheet")


def keys(disc):
    """The pictures for keyboard and mouse, all from one button of the disc."""
    base = ROOT / "build" / "key-base.raw"
    base.write_bytes(struct.pack("<1024I", *(p for row in disc["button_xbx_black"][2] for p in row)))
    subprocess.run([str(program()), "--keys", str(free_name(ROOT / "build" / "keys.png")), str(base)], check=True)


def ours(disc):
    """Our four pictures, made from the disc's as the game makes them."""
    folder = ROOT / "build"
    (folder / "button-bases.raw").write_bytes(
        struct.pack("<4096I", *(p for name in BASES for row in disc[name][2] for p in row)))
    sheet = free_name(folder / "buttons.png")
    subprocess.run([str(program()), str(sheet), str(folder / "button-bases.raw"),
                    str(folder / "button-pictures.raw")], check=True)
    words = struct.unpack("<4096I", (folder / "button-pictures.raw").read_bytes())
    return [[list(words[i * 1024 + y * 32:i * 1024 + (y + 1) * 32]) for y in range(32)] for i in range(4)]


def main():
    version, _ = take_version(sys.argv[1:])
    disc = textures(ROOT / "orig" / version)
    keys(disc)
    our_pictures = ours(disc)
    lines = [
        [disc.get("button_xbx_" + c) for c in COLUMNS],
        [our_pictures[OURS[c]] if c in OURS else disc.get("button_xbx_" + c) for c in COLUMNS],
        [disc.get("button_ps2_" + PLAYSTATION.get(c, c)) for c in COLUMNS],
        [our_pictures[OURS[c]] if c in OURS else disc.get("button_xbx_" + NINTENDO.get(c, c)) for c in COLUMNS],
        [None if c == "black" else disc.get("button_ngc_" + GAMECUBE.get(c, c)) for c in COLUMNS],
    ]
    rest = [disc[name] for name in sorted(disc)]
    width = len(COLUMNS)
    lines += [None] + [rest[i:i + width] for i in range(0, len(rest), width)]

    out = []
    for line in lines:
        if line is None:
            out += [[GROUND] * (GAP + width * (CELL + GAP))] * (2 * GAP)
            continue
        block = [[GROUND] * (GAP + width * (CELL + GAP)) for _ in range(CELL + GAP)]
        for column, picture in enumerate(line):
            if picture is None:
                continue
            rows = picture[2] if isinstance(picture, tuple) else picture
            scale = CELL // len(rows)
            for y in range(CELL):
                for x in range(CELL):
                    pixel = rows[y // scale][x // scale]
                    alpha = (pixel >> 24) / 255
                    block[GAP + y][GAP + column * (CELL + GAP) + x] = tuple(
                        round(g * (1 - alpha) + (pixel >> shift & 255) * alpha)
                        for g, shift in zip(GROUND, (16, 8, 0)))
        out += block
    path = free_name(ROOT / "build" / "buttons-all.png")
    write_png(path, len(out[0]), [bytes(v for pixel in row for v in pixel) for row in out])
    print(path)


if __name__ == "__main__":
    main()
