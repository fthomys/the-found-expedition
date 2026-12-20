"""Find the stutters: which frames took too long, and what they did.

    python tools/slow_frames.py usa                  the fight at the start of a new game
    python tools/slow_frames.py usa --level a05      turning the camera in another level
    python tools/slow_frames.py usa --limit 20 --arg=--render-scale --arg=4

Harry runs, fights and turns the camera all the way round, again and again. Every frame
above --limit milliseconds is listed with the shaders, pipelines and textures it made and
how long it waited for the card. After that comes how evenly the frames follow each other:
in the game's loop, from the renderer and on the window, and how long after the vertical
blank. Close other programs first. --pictures shows the way in
build/runs/slow-<version>/ and makes frames slow itself: look at them, never commit them.
"""

import argparse
import collections
import re
import statistics
import sys
import time

from levels import Session
from resource_names import name_hash
from run import ROOT, append_line, write_png, version_here
from script_functions import VERSIONS, Program

SLOW = re.compile(r"\[SLOW\] frame (\d+) at ([\d.]+) s: ([\d.]+) ms, (.*)")
PART = re.compile(r"(\d+) (\w+) ([\d.]+)")
MOMENT = re.compile(r"^([gds]) ([\d.]+) ([\d.]+) (\d+)$", re.MULTILINE)
MOVES = ["rright:1500", "lup+b:700", "rleft:1500", "lup+rright:1500", "b:300", "ldown:700", "rright+x:1200", "lleft+rleft:900"]


def rhythm(path, rate, seconds):
    """Print how evenly the frames came in the last `seconds` of the file FE_FRAME_TIMES wrote."""
    period = 1000 / rate
    moments = [(kind, float(end), int(blanks)) for kind, _, end, blanks in MOMENT.findall(path.read_text())]
    last = max((end for _, end, _ in moments), default=0)
    moments = [m for m in moments if m[1] > last - 1000 * seconds]
    if not moments:
        return
    # The blanks keep to a grid, and the earliest moment after one shows where it lies.
    grid = min(end - period * blanks for _, end, blanks in moments)
    print(f"{'':8}{'a second':>9}{'gap, ms: least':>16}{'median':>8}{'most':>7}{'above 1.5 blanks':>18}"
          f"{'after the blank, ms: 5 %':>26}{'50 %':>6}{'95 %':>6}   blanks from frame to frame")
    for kind, name in (("g", "game"), ("d", "drawn"), ("s", "shown")):
        own = [(end, blanks) for what, end, blanks in moments if what == kind]
        if len(own) < 3:
            continue
        gaps = [b[0] - a[0] for a, b in zip(own, own[1:])]
        steps = collections.Counter(b[1] - a[1] for a, b in zip(own, own[1:]))
        after = statistics.quantiles([end - grid - period * blanks for end, blanks in own], n=20)
        print(f"{name:8}{len(own) / seconds:9.1f}{min(gaps):16.1f}{statistics.median(gaps):8.1f}{max(gaps):7.1f}"
              f"{sum(gap > 1.5 * period for gap in gaps):18}{after[0]:26.1f}{after[9]:6.1f}{after[18]:6.1f}   "
              + ", ".join(f"{step}: {count}" for step, count in sorted(steps.items())))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("version", nargs="?", choices=VERSIONS, help="the one played when left out")
    parser.add_argument("--level", help="its name, such as a05")
    parser.add_argument("--seconds", type=float, default=60)
    parser.add_argument("--limit", type=float, default=25, help="milliseconds (25)")
    parser.add_argument("--pictures", type=float, default=0, metavar="N", help="one every N seconds")
    parser.add_argument("--window", action="store_true", help="with all a window does, but unseen")
    parser.add_argument("--arg", action="append", default=[], help="an option for the program")
    parser.add_argument("--program", help="another build of the program")
    args = parser.parse_args()
    args.version = args.version or version_here()

    folder = ROOT / "build" / "runs" / f"slow-{args.version}"
    environment = {"FE_SLOW_FRAMES": args.limit, "FE_FRAME_TIMES": folder / "frames.txt"}
    if args.window:
        environment |= {"FE_HIDE_WINDOW": "1"}
        args.arg.append("--mute")
    xbe = Program(ROOT / "orig" / args.version / "default.xbe")
    session = Session(args.version, folder, xbe, args.arg, environment, args.program,
                      hidden=not args.window, shots=bool(args.pictures))
    try:
        if not session.wait_for("GetCurLevel", lambda level: level != 0, 120, buttons=["start", "a"]):
            sys.exit(f"never reached a level, see {folder}")
        if args.level and not (time.sleep(10) or session.load(name_hash(args.level))):
            sys.exit(f"{args.level} does not load, see {folder}")
        first, began, step, pictures = len(session.lines), time.monotonic(), 0, 0
        while (passed := time.monotonic() - began) < args.seconds and session.running():
            append_line(session.pad, MOVES[step % len(MOVES)])
            step += 1
            if args.pictures and passed >= pictures * args.pictures:
                width, rows = session.picture()
                write_png(folder / f"{pictures:03}.png", width, rows)
                pictures += 1
            time.sleep(1.6)
        lines = session.lines[first:]
    finally:
        session.close()

    frames = [(float(m[2]), float(m[3]), {name: (int(count), float(spent)) for count, name, spent in PART.findall(m[4])})
              for line in lines if (m := SLOW.search(line))]
    print(f"{sum(f[1] > 25 for f in frames)} above 25 ms, {sum(f[1] > 40 for f in frames)} above 40 ms, of them with a "
          f"shader, pipeline, texture or read: {sum(f[1] > 25 and any(f[2][n][0] for n in list(f[2])[1:] if n != 'waits') for f in frames)}")
    print(f"{len(frames)} frames above {args.limit:g} ms in {args.seconds:g} s, {sum(f[1] for f in frames):.0f} ms together")
    names = list(frames[0][2]) if frames else []
    for name in names:
        print(f"  {name:10} {sum(f[2][name][0] for f in frames):6} {sum(f[2][name][1] for f in frames):8.1f} ms")
    for at, took, parts in sorted(frames, key=lambda f: -f[1])[:15]:
        print(f"{at:8.2f} s {took:7.1f} ms  " + ", ".join(f"{count} {name} {spent:.1f}"
                                                         for name, (count, spent) in parts.items() if count))
    rhythm(folder / "frames.txt", 60 if args.version == "usa" else 50, args.seconds)


if __name__ == "__main__":
    main()
