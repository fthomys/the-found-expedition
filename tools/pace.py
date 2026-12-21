"""Check that the game keeps its speed at higher frame rates.

    python tools/pace.py germany                    as in 2004, then at 120 and 240 frames a second
    python tools/pace.py usa --hz 60 144 --level b01

A program of its own runs the level as in 2004, then one for each rate with
`frame-rate` on, which without a window takes the blank's rate as the screen's.
Harry jumps where he stands, then runs straight ahead. It prints the frames a second
the game measured, the game's seconds per second, how fast Harry ran over his
fastest 0.8 seconds and how high he jumped. Rates whose lines differ from the first one's show what
the game does not scale by its frame time.
"""

import argparse
import re
import statistics
import struct
import sys
import time

from levels import FAULT, Session
from resource_names import name_hash
from run import ROOT, append_line, version_here
from script_functions import VERSIONS, Program

# docs/game-notes.md#frame-time
FRAME_TIME = {"germany": 0x00462190, "europe": 0x00465488, "usa": 0x00465488}
# In Harry's object: where he stands on the ground, and the height of his body.
POSITION, HEIGHT = 0x1D0, 0x328
PEEK = re.compile(r"\[SCRIPT\] peek ([0-9A-F]{8}): ([0-9A-F]{8})")


def as_float(word):
    return struct.unpack("<f", struct.pack("<I", word))[0]


class Probe:
    def __init__(self, session, xbe):
        self.session = session
        session.codes["GetGameTime"] = xbe.encode_call("GetGameTime")

    def values(self, addresses, wait=0.3):
        first = len(self.session.lines)
        append_line(self.session.calls, "\n".join(f"peek {a:08X}" for a in addresses))
        time.sleep(wait)
        found = {}
        for line in self.session.lines[first:]:
            if m := PEEK.search(line):
                found[int(m[1], 16)] = as_float(int(m[2], 16))
        return [found.get(a) for a in addresses]

    def clock(self):
        """(real seconds, game seconds), the real time halfway between asking and the answer."""
        asked = time.monotonic()
        answer = self.session.ask("GetGameTime", 2)
        if answer is None:
            raise SystemExit("the game does not answer GetGameTime")
        return (asked + time.monotonic()) / 2, as_float(answer)


def fastest(path, window=0.8):
    """Units a second over his fastest 0.8 seconds: a wall he runs into does not count."""
    best = 0
    for i, (at, here) in enumerate(path):
        later = [(t, there) for t, there in path[i:] if t - at >= window]
        if later and None not in here and None not in later[0][1]:
            t, there = later[0]
            best = max(best, sum((a - b) ** 2 for a, b in zip(there, here)) ** 0.5 / (t - at))
    return best


def measure(version, level, hz, xbe):
    """hz None: as in 2004."""
    folder = ROOT / "build" / "runs" / f"pace-{version}-{hz or 2004}"
    session = Session(version, folder, xbe, options=["--frame-rate", "1" if hz else "0"],
                      env={"RECOMP_VBLANK_HZ": str(hz)} if hz else {}, shots=False)
    try:
        if not session.begin_game() or not session.load(name_hash(level)):
            sys.exit(f"never reached {level}, see {folder}")
        time.sleep(9)
        probe, harry = Probe(session, xbe), session.ask("GetHarryPointer")
        where = [harry + POSITION + 4 * i for i in range(3)]
        frame_times = [t for t, in (probe.values([FRAME_TIME[version]], 0.1) for _ in range(10)) if t]

        ground, heights = probe.values([harry + HEIGHT])[0], []
        append_line(session.pad, "a")
        jumped = time.monotonic()
        while time.monotonic() - jumped < 1.6:
            heights += [h for h in probe.values([harry + HEIGHT], 0.03) if h is not None]
        jump = max(heights) - ground
        time.sleep(1.5)

        start, game_start = probe.clock()
        append_line(session.pad, "lup:2500")
        path, began = [], time.monotonic()
        while time.monotonic() - began < 2.5:
            path.append((time.monotonic(), probe.values(where, 0.1)))
        end, game_end = probe.clock()
        ran = fastest(path)

        if not session.running() or any(FAULT.search(line) for line in session.lines):
            sys.exit(f"the game has a fault, see {folder}")
    finally:
        session.close()
    return (1 / statistics.median(frame_times), (game_end - game_start) / (end - start), ran, jump)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("version", nargs="?", choices=VERSIONS, help="the one played when left out")
    parser.add_argument("--hz", type=int, nargs="+", default=[120, 240])
    parser.add_argument("--level", default="a05")
    args = parser.parse_args()
    args.version = args.version or version_here()

    xbe = Program(ROOT / "orig" / args.version / "default.xbe")
    print(f"{args.version}, {args.level}:  Hz   frames/s   game s/s   ran/s   jumped")
    for hz in [None, *args.hz]:
        fps, rate, ran, jump = measure(args.version, args.level, hz, xbe)
        print(f"{'':{len(args.version) + len(args.level) + 3}}{hz or '2004':>4}{fps:11.1f}{rate:11.2f}{ran:8.2f}{jump:9.2f}")


if __name__ == "__main__":
    main()
