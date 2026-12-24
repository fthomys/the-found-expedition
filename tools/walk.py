"""Do a list of things in a running level and take pictures on the way.

    python tools/walk.py usa a05 shot press:start shot press:down shot
    python tools/walk.py usa a05 set:original-picture:1 shot set:original-picture:0 shot
    python tools/walk.py usa a05 poke:411464:3FE38E39 LoadLevel:a14 wait:8 shot
    python tools/walk.py germany a05 shot --name one --arg=--render-scale --arg=3 --columns 2

The level comes first, then in this order:

    shot            a picture
    press:start     a button, the stick or both, in the words of the toolkit's
                    RECOMP_PAD_SCRIPT, such as press:lup+a:700; then one second
    key:w+space:700 keys and the mouse's buttons for so many milliseconds, by SDL's names with _ for a
                    space (left_shift), and mouse-left, mouse-right, wheel-up and so on; then as long
    mouse:200:0     moves the mouse to the right, down with the second number
    point:0.3:0.5   puts its pointer there in a menu, from the left and from the top
    wait:5          seconds
    anything else   a call as tools/run.py --call takes it: a function of the game's
                    scripts, set:NAME:VALUE or poke:ADDRESS:WORD

--before does such calls right at the start of the program. The pictures and
sheet.png with all of them go to build/runs/walk-<name>/, squeezed on a wide
screen as they were drawn, or with --shape 16/9 as a window of that shape shows
them. Walks with different names can run at the same time.
"""

import argparse
import sys
import time
from pathlib import Path

from compare_options import enlarge, newest_picture
from levels import Session
from resource_names import name_hash
from run import append_line, take_version, write_png
from script_functions import Program

ROOT = Path(__file__).resolve().parent.parent


def shrink(picture, width):
    """Every so many pixels one, down to about the wanted width."""
    wide, rows = picture
    step = max(1, wide // width)
    return [b"".join(row[x:x + 3] for x in range(0, 3 * (wide // step * step), 3 * step))
            for row in rows[::step]]


def as_shown(picture, shape):
    """Without the black lines, and stretched to the shape of the window."""
    wide, rows = picture
    times = wide // 640
    rows = rows[16 * times:464 * times]
    height = round(wide / shape)
    return wide, [rows[y * len(rows) // height] for y in range(height)]


def walk(session, xbe, level, actions):
    if not session.begin_game():
        sys.exit("never reached a level")
    if not session.load(name_hash(level)):
        sys.exit(f"{level} does not load")
    time.sleep(6)  # the fade
    for action in actions:
        kind, _, rest = action.partition(":")
        if kind == "shot":
            if picture := newest_picture(session):
                yield picture
        elif kind == "press":
            append_line(session.pad, rest)
            time.sleep(1)
        elif kind == "wait":
            time.sleep(float(rest))
        elif kind == "key":
            append_line(session.calls, xbe.encode_call(action))
            time.sleep(int(rest.split(":")[1]) / 1000 + 0.3)
        else:
            append_line(session.calls, xbe.encode_call(action))
            time.sleep(0.5)


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("words", nargs="+", metavar="[VERSION] LEVEL ACTION")
    parser.add_argument("--before", action="append", default=[], metavar="CALL")
    parser.add_argument("--name", help="of the folder (default: the version)")
    parser.add_argument("--arg", action="append", default=[], metavar="OPTION",
                        help="passed on to the program")
    parser.add_argument("--shape", help="of the window, such as 16/9")
    parser.add_argument("--columns", type=int, default=3)
    parser.add_argument("--width", type=int, default=640, help="of a picture in the sheet")
    args = parser.parse_args()
    args.version, rest = take_version(args.words)
    if len(rest) < 2:
        parser.error("name a level and at least one action")
    args.level, args.actions = rest[0], rest[1:]

    xbe = Program(ROOT / "orig" / args.version / "default.xbe")
    folder = ROOT / "build" / "runs" / f"walk-{args.name or args.version}"
    session = Session(args.version, folder, xbe, args.arg, {"FE_GPU_FULL_SHOTS": 1})
    pictures = []
    try:
        for call in args.before:
            append_line(session.calls, xbe.encode_call(call))
        for picture in walk(session, xbe, args.level, args.actions):
            if args.shape:
                across, down = map(float, args.shape.split("/"))
                picture = as_shown(picture, across / down)
            pictures.append(picture)
            write_png(folder / f"{len(pictures)}.png", *picture)
    finally:
        session.close()

    lines = []
    for at in range(0, len(pictures), args.columns):
        line = [enlarge((len(rows[0]) // 3, rows), args.width)
                for rows in (shrink(picture, args.width) for picture in pictures[at:at + args.columns])]
        height = max(map(len, line))
        for rows in line:
            rows += [bytes(len(rows[0]))] * (height - len(rows))
        lines += [b"".join(parts) for parts in zip(*line)]
    if lines:
        widest = max(map(len, lines))
        write_png(folder / "sheet.png", widest // 3, [row.ljust(widest, b"\0") for row in lines])
        print(folder / "sheet.png", f"{len(pictures)} pictures")
    if not session.running() and session.process.returncode not in (None, 1, -9):
        print(f"the program ended by itself with {session.process.returncode & 0xFFFFFFFF:#x}")


if __name__ == "__main__":
    sys.exit(main())
