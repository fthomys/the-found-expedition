"""Measure how long Harry takes to turn round, without and with the fix.

    python tools/turning.py usa                 in a05, with quick-turn 0 and 1
    python tools/turning.py germany --level b01 --turns 8

Harry runs to and fro in one place. At each turn his direction and his velocity are read from
his object in every frame (docs/game-notes/objects.md). The times count from the frame in which the
game wants him to face the other way. Where he was slow before or after it, as in front of a
wall, a turn does not count. --values prints what was read.
"""

import argparse
import math
import re
import statistics
import sys
import time

from levels import FAULT, Session
from resource_names import name_hash
from run import ROOT, append_line, version_here
from script_functions import VERSIONS, Program

VELOCITY, HEADING, WANTED, STATE, STICK = 0x330, 0x33C, 0x340, 0x3DC, 0xB80
HOLD = 1.3


def difference(a, b):
    return abs((a - b + math.pi) % (2 * math.pi) - math.pi)


class Watch:
    """Reads Harry's values in every frame for as long as it runs."""

    def __init__(self, session):
        self.session = session
        harry = session.ask("GetHarryPointer")
        if not harry:
            raise SystemExit("the game names no Harry")
        self.places = [harry + at for at in (VELOCITY, VELOCITY + 4, HEADING, WANTED, STATE, STICK, STICK + 4)]
        self.line = re.compile(r"\[SCRIPT\] peek ([0-9A-F]{8}): ([0-9A-F]{8}) \(([^)]+)\)")
        self.state = harry + STATE

    def samples(self, seconds, calls):
        """[(time, velocity x, velocity y, direction, wanted direction, state, stick y, stick x)].
        `calls` are made on the way, each at its time."""
        first, begin, stamps = len(self.session.lines), time.monotonic(), []
        while (now := time.monotonic() - begin) < seconds:
            while calls and calls[0][0] <= now:
                append_line(self.session.calls, calls.pop(0)[1])
            append_line(self.session.calls, "\n".join(f"peek {place:08X}" for place in self.places))
            stamps.append(now)
            time.sleep(1 / 120)
        time.sleep(0.5)
        values = {place: [] for place in self.places}
        for line in self.session.lines[first:]:
            if m := self.line.search(line):
                place = int(m[1], 16)
                values[place].append(int(m[2], 16) & 0xFFFF if place == self.state else float(m[3]))
        return list(zip(stamps, *(values[place] for place in self.places)))


def run_to_and_fro(session, turns):
    """The stick goes from one side to the other without a pause: steps with times of their own."""
    append_line(session.pad, "lup:100")
    end = time.monotonic() + 5
    while time.monotonic() < end:
        if times := [int(m[1]) for line in session.lines[-400:] if (m := re.search(r'PAD: live "lup:100" at t=(\d+)', line))]:
            break
        time.sleep(0.02)
    else:
        raise SystemExit("the game does not read the stick")
    hold = round(1000 * HOLD)
    steps = [f"{times[-1] + 600 + n * hold}:{'ldown' if n % 2 else 'lup'}:{hold}" for n in range(turns + 1)]
    append_line(session.pad, "lthumb:1," + ",".join(steps))


def turn(samples):
    """Milliseconds until he faces the new way, slides the old one no more, and is fast again.
    The second sample is the first with the new direction."""
    start, before = samples[1][0], math.hypot(*samples[0][1:3])
    along = [-math.sin(wanted) * x + math.cos(wanted) * y for _, x, y, _, wanted, *_ in samples[1:]]
    fastest = max(along)
    if min(before, fastest) < 5:
        return None
    found = {}
    for (at, _, _, heading, wanted, *_), speed in zip(samples[1:], along):
        for name, reached in (("faces", difference(heading, wanted) < 0.3), ("slides", speed >= 0),
                              ("runs", speed > 0.8 * fastest)):
            if reached:
                found.setdefault(name, 1000 * (at - start))
    return found if len(found) == 3 else None


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("version", nargs="?", choices=VERSIONS, help="the one played when left out")
    parser.add_argument("--level", default="a05")
    parser.add_argument("--turns", type=int, default=4, help="for each of the two")
    parser.add_argument("--values", action="store_true")
    args = parser.parse_args()
    args.version = args.version or version_here()

    xbe = Program(ROOT / "orig" / args.version / "default.xbe")
    folder = ROOT / "build" / "runs" / f"turning-{args.version}"
    session = Session(args.version, folder, xbe, shots=False)
    found = {0: [], 1: []}
    try:
        if not session.begin_game() or not session.load(name_hash(args.level)):
            sys.exit(f"never reached {args.level}, see {folder}")
        time.sleep(8)
        watch, count = Watch(session), 2 * args.turns
        run_to_and_fro(session, count)
        # Switched halfway between two turns; two turns each, so that both see him run both ways.
        switches = [(0.6 + HOLD * (n + 0.5), n // 2 % 2) for n in range(count)]
        samples = watch.samples(0.6 + HOLD * (count + 1), [(at, f"set quick-turn {fix}") for at, fix in switches])
        starts = [i for i in range(1, len(samples)) if difference(samples[i][4], samples[i - 1][4]) > 2]
        for i, end in zip(starts, [*starts[1:], len(samples)]):
            fix = [fix for at, fix in [(0, 0), *switches] if at <= samples[i][0]][-1]
            times = turn(samples[i - 1:end])
            if times:
                found[fix].append(times)
            if args.values:
                print(f"quick-turn {fix}: {times}")
                for before, now in zip(samples[i - 1:end], samples[i:end]):
                    if now[1:] != before[1:] and now[0] < samples[i][0] + 0.5:
                        print("  {:4.0f} ms  v {:7.2f} {:7.2f}  faces {:6.3f}  wanted {:6.3f}  state {:02X}  stick {:5.2f} {:5.2f}"
                              .format(1000 * (now[0] - samples[i][0]), *now[1:]))
        if not session.running() or any(FAULT.search(line) for line in session.lines):
            sys.exit(f"the game has a fault, see {folder}")
    finally:
        session.close()

    print(f"{args.version}, {args.level}; ms until he     faces the new way   slides no more   runs at 80 %   turns")
    for fix, name in ((0, "as in 2004"), (1, "with the fix")):
        if not found[fix]:
            print(f"{name:26} no turn was seen")
            continue
        middle = [statistics.median(times[what] for times in found[fix]) for what in ("faces", "slides", "runs")]
        print(f"{name:26}{middle[0]:24.0f}{middle[1]:17.0f}{middle[2]:15.0f}{len(found[fix]):8}")


if __name__ == "__main__":
    main()
