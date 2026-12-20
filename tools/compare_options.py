"""Show the same place in a level with different options of the program.

    python tools/compare_options.py usa a05 "--original-picture 1" "--render-scale 3"
    python tools/compare_options.py usa a05 b01 "" "--anisotropy 1" --crop 200,120,160,120
    python tools/compare_options.py usa a05 "--gpu direct3d12" "--gpu vulkan" --wait 12

Levels come first, then the sets of options, each in quotes. Every set gets a
program of its own, all at once. They load a level, stand still for --wait
seconds and take a picture as large as it was drawn, so people and leaves are
not in exactly the same pose. Do not measure speed this way: the programs slow
each other down.

build/runs/options/ holds <level>-<number>.png for each set and <level>.png with
all of them side by side, scaled to the largest. --crop cuts out a part first,
given in the game's pixels (640x480). The pictures show the game's artwork: look
at them, never commit them.
"""

import argparse
import shutil
import sys
import threading
import time
from pathlib import Path

from levels import Session
from resource_names import name_hash, read_index
from run import read_bmp, take_version, write_png
from script_functions import Program

ROOT = Path(__file__).resolve().parent.parent
FOLDER = ROOT / "build" / "runs" / "options"


def newest_picture(session):
    """A picture that is taken from now on, not one from before."""
    before = set(session.folder.glob("shot-*.bmp"))
    end = time.monotonic() + 20
    while time.monotonic() < end and session.running():
        new = sorted(set(session.folder.glob("shot-*.bmp")) - before)
        if len(new) > 1:  # the first one is written completely by now
            return read_bmp(new[0])
        time.sleep(0.2)
    return None


def visit(version, number, options, levels, args, xbe, pictures):
    session = Session(version, FOLDER / f"program-{number}", xbe, options.split(),
                      {"FE_GPU_FULL_SHOTS": 1})
    try:
        if not session.begin_game():
            print(f"{options!r} never reached a level", flush=True)
            return
        for name, value in levels:
            if not session.load(value):
                print(f"{options!r} does not load {name}", flush=True)
                return
            time.sleep(args.wait)
            if picture := newest_picture(session):
                width, rows = picture
                write_png(FOLDER / f"{name}-{number}.png", width, rows)
                pictures[name, number] = picture
                print(f"{name} with {options!r}: {width}x{len(rows)}", flush=True)
    finally:
        session.close()


def cut(picture, crop):
    width, rows = picture
    times = width // 640
    x, y, w, h = (times * value for value in crop)
    return w, [row[3 * x:3 * (x + w)] for row in rows[y:y + h]]


def enlarge(picture, wanted):
    """Every pixel as a square, up to about the wanted width."""
    width, rows = picture
    times = max(1, wanted // width)
    if times == 1:
        return rows
    wide = [b"".join(row[x:x + 3] * times for x in range(0, len(row), 3)) for row in rows]
    return [row for row in wide for _ in range(times)]


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("what", nargs="+", metavar="[VERSION] LEVEL")
    parser.add_argument("--wait", type=float, default=8, help="seconds in the level")
    parser.add_argument("--crop", help="x,y,width,height in the game's pixels")
    # A set of options begins with dashes, which argparse would take for its own.
    sets = [text for text in sys.argv[1:] if not text or text.startswith("--") and " " in text]
    args = parser.parse_args([text for text in sys.argv[1:] if text not in sets])
    if not sets:
        parser.error('name at least one set of options, such as "" or "--render-scale 3"')
    args.version, args.what = take_version(args.what)
    if not args.what:
        parser.error("name at least one level")

    disc = ROOT / "orig" / args.version
    known = read_index(disc / "index.ind")["Levels"]
    levels = [(name, value if (value := name_hash(name)) in known else int(name, 16))
              for name in args.what]
    shutil.rmtree(FOLDER, ignore_errors=True)
    FOLDER.mkdir(parents=True)
    xbe, pictures = Program(disc / "default.xbe"), {}
    threads = [threading.Thread(target=visit, args=(args.version, number, options, levels, args,
                                                    xbe, pictures))
               for number, options in enumerate(sets)]
    for thread in threads:
        thread.start()
    for thread in threads:
        thread.join()

    crop = [int(value) for value in args.crop.split(",")] if args.crop else [0, 0, 640, 480]
    for name, _ in levels:
        line = [cut(pictures[name, number], crop) for number in range(len(sets))
                if (name, number) in pictures]
        if not line:
            continue
        widest = max(width for width, _ in line)
        large = [enlarge(picture, widest) for picture in line]
        height = max(map(len, large))
        black = [bytes(len(rows[0])) for rows in large]
        rows = [b"".join(rows[y] if y < len(rows) else empty
                         for rows, empty in zip(large, black)) for y in range(height)]
        write_png(FOLDER / f"{name}.png", len(rows[0]) // 3, rows)
        print(FOLDER / f"{name}.png")


if __name__ == "__main__":
    sys.exit(main())
