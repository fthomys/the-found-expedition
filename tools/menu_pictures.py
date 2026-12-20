"""Pictures of the menus, button by button from the title screen.

    python tools/menu_pictures.py start up up a                  the main menu, then the options
    python tools/menu_pictures.py usa start up up a down down a --name ours

After each button comes a picture, as large as it was drawn, into build/runs/menu-<name>/,
and sheet.png holds them all. Buttons are those of RECOMP_PAD_SCRIPT; the run has no
window. The pictures show the game's artwork: look at them, never commit them.
"""

import argparse
import sys
import time

from compare_options import newest_picture
from levels import Session
from run import ROOT, append_line, take_version, write_png
from script_functions import Program
from walk import shrink


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("buttons", nargs="+", metavar="[VERSION] BUTTON")
    parser.add_argument("--name", help="of the folder (default: the version)")
    parser.add_argument("--wait", type=float, default=2, help="seconds after each button")
    parser.add_argument("--arg", action="append", default=[], metavar="OPTION", help="an option for the program")
    args = parser.parse_args()
    args.version, args.buttons = take_version(args.buttons)
    if not args.buttons:
        parser.error("name at least one button")

    folder = ROOT / "build" / "runs" / f"menu-{args.name or args.version}"
    session = Session(args.version, folder, Program(ROOT / "orig" / args.version / "default.xbe"), args.arg,
                      {"FE_GPU_FULL_SHOTS": 1})
    pictures = []
    try:
        time.sleep(9)  # the quick start reaches the title in a few seconds
        for number, button in enumerate(args.buttons):
            append_line(session.pad, button)
            time.sleep(args.wait)
            if picture := newest_picture(session):
                pictures.append(picture)
                write_png(folder / f"{number:02}-{button}.png", *picture)
    finally:
        session.close()
    if not pictures:
        sys.exit(f"no pictures, see {folder / 'run.log'}")
    rows = [shrink(picture, 480) for picture in pictures]
    width = max(len(row[0]) for row in rows)
    lines = []
    for at in range(0, len(rows), 4):
        group = rows[at:at + 4]
        height = max(len(rows_) for rows_ in group)
        for y in range(height):
            lines.append(b"".join((r[y] if y < len(r) else bytes(len(r[0]))).ljust(width, b"\0") for r in group)
                         .ljust(4 * width, b"\0"))
    write_png(folder / "sheet.png", len(lines[0]) // 3, lines)
    print(folder / "sheet.png", len(pictures), "pictures")


if __name__ == "__main__":
    main()
