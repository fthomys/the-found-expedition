"""Find the stutters: which frames took too long, and what they did.

    python tools/slow_frames.py usa                  the fight at the start of a new game
    python tools/slow_frames.py usa --level a05      turning the camera in another level
    python tools/slow_frames.py usa --limit 20 --arg=--render-scale --arg=4

Harry runs, fights and turns the camera all the way round, again and again. Every frame
above --limit milliseconds is listed with the shaders, pipelines and textures it made and
how long it waited for the card. Close other programs first. --pictures shows the way in
build/runs/slow-<version>/ and makes frames slow itself: look at them, never commit them.
"""

import argparse
import re
import sys
import time

from levels import Session
from resource_names import name_hash
from run import ROOT, append_line, write_png
from script_functions import VERSIONS, Program

SLOW = re.compile(r"\[SLOW\] frame (\d+) at ([\d.]+) s: ([\d.]+) ms, (.*)")
PART = re.compile(r"(\d+) (\w+) ([\d.]+)")
MOVES = ["rright:1500", "lup+b:700", "rleft:1500", "lup+rright:1500", "b:300", "ldown:700", "rright+x:1200", "lleft+rleft:900"]


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("version", choices=VERSIONS)
    parser.add_argument("--level", help="its name, such as a05")
    parser.add_argument("--seconds", type=float, default=60)
    parser.add_argument("--limit", type=float, default=25, help="milliseconds (25)")
    parser.add_argument("--pictures", type=float, default=0, metavar="N", help="one every N seconds")
    parser.add_argument("--window", action="store_true", help="with all a window does, but unseen")
    parser.add_argument("--arg", action="append", default=[], help="an option for the program")
    parser.add_argument("--program", help="another build of the program")
    args = parser.parse_args()

    environment = {"FE_SLOW_FRAMES": args.limit}
    if args.window:
        environment |= {"FE_HIDE_WINDOW": "1"}
        args.arg.append("--mute")
    xbe = Program(ROOT / "orig" / args.version / "default.xbe")
    folder = ROOT / "build" / "runs" / f"slow-{args.version}"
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


if __name__ == "__main__":
    main()
