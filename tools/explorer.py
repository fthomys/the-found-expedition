"""Set the explorer of the Crash Site free and see whether Harry gets his controls back.

    python tools/explorer.py                            on the disc the player plays
    python tools/explorer.py germany europe usa france  side by side
    python tools/explorer.py usa --speed 200            he falls that fast at the end
    python tools/explorer.py usa --window --arg=--anti-aliasing --arg=8     to look at it

Harry is put in front of the cage, it breaks, and he takes the idol he is offered. From then on
his controls are locked until the explorer is gone, about six seconds
(docs/game-notes/explorers.md). How fast he falls depends on the length of two frames; from
64 units a second on the game waited for good, so --speed 200 shows whether the fix works.
Logs and pictures go to build/runs/explorer-<version>/.
"""

import argparse
import struct
import sys
import threading
import time

from levels import Session
from resource_names import name_hash
from run import ROOT, append_line, version_here
from script_functions import VERSIONS, Program

LEVEL, CAGE = "a03", "HAVOK_Breakable15"
NATIVES = [f"BEAST_BasicNative0{i}" for i in range(1, 5)] + ["BEAST_RenegadeNative04"]
# docs/game-notes/objects.md: an explorer, an idol, Harry.
PLACE, IDOL, IDOL_TAKEN, FALL = 0x360, 0x708, 0x70C, 0x74C
IDOL_PLACE, STATE, LOCKED = 0xF0, 0x3DC, 0x65C
OFFERED = 0x10000       # +0x70E, in the word at IDOL_TAKEN
PATIENCE = 13           # seconds; the farewell takes six


def as_float(word):
    return struct.unpack("<f", struct.pack("<I", word))[0]


class Rescue:
    def __init__(self, version, options, window):
        self.xbe = Program(ROOT / "orig" / version / "default.xbe")
        self.session = Session(version, ROOT / "build" / "runs" / f"explorer-{version}", self.xbe,
                               [*options, *(["--mute"] if window else [])], hidden=not window)
        for name, call in (("films", "AreAnyCinematicsPlaying"), ("explorer", "FindInstance:Explorer01")):
            self.session.codes[name] = self.xbe.encode_call(call)

    def call(self, text):
        append_line(self.session.calls, self.xbe.encode_call(text))

    def words(self, *addresses):
        words = self.session.peek(addresses)
        if words is None:
            raise RuntimeError("the game does not answer")
        return words

    def floats(self, *addresses):
        return map(as_float, self.words(*addresses))

    def wait(self, seconds, ready, what):
        end = time.monotonic() + seconds
        while not ready():
            if time.monotonic() > end:
                raise RuntimeError(what)
            time.sleep(0.1)

    def put_harry(self, x, y):
        self.call(f"ResetCharacterPosition:{self.harry:X}:{x}/{y}/-1")

    def begin(self):
        session = self.session
        if not session.begin_game() or not session.load(name_hash(LEVEL)):
            raise RuntimeError("never reached the level")
        session.wait_for("films", lambda playing: not playing, 40)
        self.harry, self.explorer = session.ask("GetHarryPointer"), session.ask("explorer")
        # The film leaves him on the ground, and who is moved while he gets up dies.
        self.wait(20, lambda: not self.words(self.harry + STATE)[0] & 0xFFFF, "Harry does not get up")
        time.sleep(1)
        for native in NATIVES:
            self.call(f"SetBeastPosition:{native}:0/900/-300")
        x, y = self.floats(self.explorer + PLACE, self.explorer + PLACE + 4)
        self.put_harry(x + 4, y + 4)
        time.sleep(3)   # the camera flies there, and the explorer does not notice the cage before
        self.call(f"BreakHavokBreakable:{CAGE}:0/0/1:1000:1")
        self.wait(15, lambda: self.words(self.explorer + IDOL_TAKEN)[0] & OFFERED, "the explorer offers no idol")

    def take_idol(self):
        idol, = self.words(self.explorer + IDOL)
        x, y, idol_x, idol_y = self.floats(self.explorer + PLACE, self.explorer + PLACE + 4,
                                           idol + IDOL_PLACE, idol + IDOL_PLACE + 4)
        away = 3.6 / (((idol_x - x) ** 2 + (idol_y - y) ** 2) ** 0.5 or 1)
        self.put_harry(x + (idol_x - x) * away, y + (idol_y - y) * away)
        time.sleep(0.5)
        for reach in 3 * ["rright", "rup", "rleft", "rdown", "rright+rup", "rleft+rup"]:
            append_line(self.session.pad, f"{reach}:600")
            time.sleep(0.7)
            if self.words(self.explorer + IDOL_TAKEN)[0] & 1:
                return
        raise RuntimeError("Harry does not reach the idol")

    def farewell(self, speed):
        """Seconds until Harry has his controls back, None for never, and how fast the explorer fell."""
        fall = [self.explorer + FALL + 4 * i for i in range(3)]
        began, fell = time.monotonic(), 0
        while time.monotonic() - began < PATIENCE:
            locked, *fallen = self.words(self.harry + LOCKED, *fall)
            if not fell and any(fallen):
                fell = sum(as_float(word) ** 2 for word in fallen) ** 0.5
                if speed:
                    word, = struct.unpack("<I", struct.pack("<f", -speed))
                    append_line(self.session.calls, f"poke {fall[2]:X} {word:X}")
                    fell = speed
            if fell and not locked & 0xFF:
                return time.monotonic() - began, fell
        return None, fell


def rescue(version, args, results):
    run = Rescue(version, args.arg, args.window)
    try:
        run.begin()
        run.take_idol()
        seconds, fell = run.farewell(args.speed)
        after = f"after {seconds:.1f} s" if seconds else f"NOT within {PATIENCE} s"
        results[version] = seconds is not None, f"controls back {after}, he fell with {fell:.0f} units a second"
    except RuntimeError as problem:
        results[version] = False, f"{problem}, see {run.session.folder}"
    finally:
        run.session.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("versions", nargs="*", metavar="VERSION", help="the one played when left out")
    parser.add_argument("--speed", type=float, default=0, help="of the fall, in units a second")
    parser.add_argument("--window", action="store_true", help="show the game")
    parser.add_argument("--arg", action="append", default=[], metavar="OPTION", help="passed on to the program")
    args = parser.parse_args()
    versions, results = args.versions or [version_here()], {}
    if unknown := set(versions) - set(VERSIONS):
        parser.error(f"no version {' '.join(unknown)}")
    runs = [threading.Thread(target=rescue, args=(version, args, results)) for version in versions]
    for run in runs:
        run.start()
    for run in runs:
        run.join()
    for version in versions:
        print(f"{version:8} {results.get(version, (False, 'ended with an error'))[1]}")
    return not all(results.get(version, (False,))[0] for version in versions)


if __name__ == "__main__":
    sys.exit(main())
