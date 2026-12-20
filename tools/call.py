"""Send calls to the game tools/visit.py started, or keep the frame it draws now.

    python tools/call.py HarryAddInventoryItem:tnt
    python tools/call.py HarryQueueInventoryItem:emptyhands     put the torch away
    python tools/call.py GetHarryMaxHealth SetHarryCurHealth:5
    python tools/call.py DamageInstance:StClair01:100
    python tools/call.py --keep on      the draws and the picture of now, with --record

Name the version first when the game is not the disc the player plays, such as
`call.py usa GetCurLevel`.

A call is what tools/run.py --call takes; answers come from the [SCRIPT] lines of
build/runs/visit/run.log. --keep copies build/runs/visit/batches.txt to keep-NAME.txt and
the newest whole picture to keep-NAME.png; tools/frame_diff.py compares two of them.
Instance names for DamageInstance are in tools/level_info.py --words.
"""

import argparse
import re
import shutil
import sys
import time

from run import ROOT, append_line, read_bmp, take_version, write_png
from script_functions import Program

FOLDER = ROOT / "build" / "runs" / "visit"
ANSWER = re.compile(r"\[SCRIPT\] [0-9A-F]{8} with \d+ arguments?, result ([0-9A-F]{8})")


def answers():
    log = FOLDER / "run.log"
    return ANSWER.findall(log.read_text(encoding="utf-8", errors="replace")) if log.exists() else []


def keep(name):
    """The renderer writes the list anew each second, so wait for a whole one."""
    source, target = FOLDER / "batches.txt", FOLDER / f"keep-{name}.txt"
    end = time.monotonic() + 5
    while time.monotonic() < end:
        before = source.stat().st_size if source.exists() else 0
        time.sleep(0.3)
        text = source.read_text(encoding="utf-8", errors="replace") if source.exists() else ""
        if text.startswith("draw") and len(text.encode("utf-8", "replace")) >= before:
            target.write_text(text, encoding="utf-8")
            break
    else:
        sys.exit(f"no whole frame in {source}: was the game started with --record?")
    pictures = sorted(FOLDER.glob("shot-*.bmp"))
    if len(pictures) > 1:
        write_png(FOLDER / f"keep-{name}.png", *read_bmp(pictures[-2]))
    print(target, text.count("\ndraw") + 1, "draws")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("calls", nargs="*", metavar="[VERSION] CALL")
    parser.add_argument("--keep", metavar="NAME")
    args = parser.parse_args()
    if not (FOLDER / "calls.txt").exists():
        sys.exit("no game of tools/visit.py is running")

    version, calls = take_version(args.calls)
    xbe = Program(ROOT / "orig" / version / "default.xbe")
    for call in calls:
        before = len(answers())
        append_line(FOLDER / "calls.txt", xbe.encode_call(call))
        # The game takes up calls between frames, sometimes seconds apart while it loads.
        end = time.monotonic() + 15
        while len(answers()) <= before and time.monotonic() < end:
            time.sleep(0.2)
        found = answers()
        print(call, "->", f"0x{found[-1]}" if len(found) > before else "no answer yet")
    if args.keep:
        keep(args.keep)


if __name__ == "__main__":
    main()
