"""Pictures that compare the effects on the picture, each level side by side.

    python tools/effect_pictures.py                 a05 on the disc played last
    python tools/effect_pictures.py germany c09 --scale 2

Opens the level once for each level of sharpening and of bloom, without a window, and
keeps the frame at the size it was drawn. build/effects-sharpen.png shows the same
part of the picture at Off, Light and Strong, twice as large; build/effects-bloom.png
the whole picture, half as large. They show the game's artwork: never commit them.
"""

import argparse
import shutil
import time

from levels import Session
from resource_names import name_hash
from run import ROOT, read_bmp, take_version, write_png
from script_functions import Program

FOLDER = ROOT / "build" / "runs" / "effects"


def frame(version, level, scale, options):
    """The newest picture of a run at the level with these options, as (width, rows)."""
    user = FOLDER / "user"
    shutil.rmtree(FOLDER, ignore_errors=True)
    user.mkdir(parents=True)
    xbe = Program(ROOT / "orig" / version / "default.xbe")
    arguments = ["--user-dir", str(user), "--mute", "--render-scale", str(scale), "--anti-aliasing", "4",
                 "--detail", "0", "--colors", "0", *options]
    session = Session(version, FOLDER, xbe, arguments, {"FE_GPU_FULL_SHOTS": "1", "FE_HIDE_WINDOW": "1"},
                      hidden=True, shots=True)
    try:
        if not session.begin_game() or not session.load(name_hash(level)):
            raise SystemExit(f"{level} did not load, see {FOLDER / 'run.log'}")
        time.sleep(8)
    finally:
        session.close()
    return read_bmp(sorted(FOLDER.glob("shot-*.bmp"))[-2])


def side_by_side(pictures, crop, times):
    """`crop` (x, y, width, height, as parts of the picture) of each, `times` as large."""
    rows_out = []
    gap = b"\x40\x40\x40" * 8
    cut = []
    for width, rows in pictures:
        x, y = int(crop[0] * width), int(crop[1] * len(rows))
        w, h = int(crop[2] * width), int(crop[3] * len(rows))
        part = [row[3 * x:3 * (x + w)] for row in rows[y:y + h]]
        if times == 2:
            part = [b"".join(row[i:i + 3] * 2 for i in range(0, len(row), 3)) for row in part for _ in (0, 1)]
        elif times == 0.5:
            part = [b"".join(row[i:i + 3] for i in range(0, len(row), 6)) for row in part[::2]]
        cut.append(part)
    for y in range(min(len(p) for p in cut)):
        rows_out.append(gap.join(p[y] for p in cut))
    return len(rows_out[0]) // 3, rows_out


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("words", nargs="*", metavar="[VERSION] [LEVEL]")
    parser.add_argument("--scale", type=int, default=3, help="times 640x480, 3 by default")
    args = parser.parse_args()
    version, rest = take_version(args.words)
    level = rest[0] if rest else "a05"

    sharpen = [frame(version, level, args.scale, ["--sharpen", str(n), "--bloom", "0"]) for n in (0, 1, 2)]
    width, rows = side_by_side(sharpen, (0.55, 0.3, 0.25, 0.35), 2)
    write_png(ROOT / "build" / "effects-sharpen.png", width, rows)
    bloom = [frame(version, level, args.scale, ["--sharpen", "0", "--bloom", str(n)]) for n in (0, 1, 2)]
    width, rows = side_by_side(bloom, (0.0, 0.0, 1.0, 1.0), 0.5)
    write_png(ROOT / "build" / "effects-bloom.png", width, rows)
    print(ROOT / "build" / "effects-sharpen.png")
    print(ROOT / "build" / "effects-bloom.png")


if __name__ == "__main__":
    main()
