"""Compare how fast two builds of the program run the game.

    python tools/speed.py usa --against OLD.exe                 in a05 and b01
    python tools/speed.py usa a05 --against OLD.exe --hz 1000   as fast as it can
    python tools/speed.py usa a05                               only the current build

Each build runs alone and in turns (new, old, old, new), so that whatever else the
computer does meets both. Harry stands still. For every level it prints the frames a
second and the processor time the program took for each second and for each frame.
The frame rate is held at the disc's 50 or 60; --hz lets the screen run faster.
Close other programs first: a build or a game next to it spoils the numbers.
"""

import argparse
import statistics
import subprocess
import sys
import time
from pathlib import Path

from levels import FAULT, FRAMES, Session
from resource_names import name_hash
from run import ROOT, take_version
from script_functions import Program


def processor_seconds(process):
    if sys.platform == "win32":
        import ctypes
        from ctypes import wintypes
        times = [wintypes.FILETIME() for _ in range(4)]
        if not ctypes.windll.kernel32.GetProcessTimes(wintypes.HANDLE(int(process._handle)),
                                                      *map(ctypes.byref, times)):
            raise OSError("no times of the process")
        return sum((t.dwHighDateTime << 32 | t.dwLowDateTime) / 1e7 for t in times[2:])
    text = subprocess.run(["ps", "-o", "time=", "-p", str(process.pid)], capture_output=True,
                          text=True).stdout.strip()
    days, _, clock = text.rpartition("-")
    seconds = 0.0
    for part in clock.split(":"):
        seconds = 60 * seconds + float(part)
    return seconds + 86400 * int(days or 0)


def measure(program, args, xbe, folder):
    """{level: (frames a second, processor seconds a second)} of one run."""
    env = {"RECOMP_VBLANK_HZ": args.hz} if args.hz else {}
    session = Session(args.version, folder, xbe, args.arg, env, program)
    found = {}
    try:
        if not session.begin_game():
            raise SystemExit(f"{program or 'the current build'} never reached a level, see {folder}")
        for level in args.levels:
            if not session.load(name_hash(level)):
                raise SystemExit(f"{program or 'the current build'} does not load {level}, see {folder}")
            time.sleep(args.settle)
            first, used, start = len(session.lines), processor_seconds(session.process), time.monotonic()
            time.sleep(args.seconds)
            used, passed = processor_seconds(session.process) - used, time.monotonic() - start
            lines = session.lines[first:]
            if not session.running() or any(FAULT.search(line) for line in lines):
                raise SystemExit(f"{program or 'the current build'} has a fault in {level}, see {folder}")
            rates = [float(m[1]) for line in lines if (m := FRAMES.search(line))]
            found[level] = statistics.mean(rates) if rates else float("nan"), used / passed
    finally:
        session.close()
    return found


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("levels", nargs="*", metavar="[VERSION] LEVEL", help="a05 and b01 when none is named")
    parser.add_argument("--against", type=Path, help="another build of the program")
    parser.add_argument("--hz", type=int, help="refresh rate of the screen the game sees")
    parser.add_argument("--seconds", type=float, default=20, help="measured in each level")
    parser.add_argument("--settle", type=float, default=8, help="waited before that")
    parser.add_argument("--arg", action="append", default=[], metavar="OPTION",
                        help="passed on to the program")
    args = parser.parse_args()
    args.version, args.levels = take_version(args.levels)
    args.levels = args.levels or ["a05", "b01"]

    xbe = Program(ROOT / "orig" / args.version / "default.xbe")
    order = ["new", "old", "old", "new"] if args.against else ["new", "new"]
    results = {name: [] for name in order}
    for number, name in enumerate(order):
        folder = ROOT / "build" / "runs" / f"speed-{args.version}" / f"{number}-{name}"
        run = measure(args.against.resolve() if name == "old" else None, args, xbe, folder)
        results[name].append(run)
        print(f"run {number + 1} of {len(order)}, {name}: " + ", ".join(
            f"{level} {rate:.1f} fps {load:.2f} s/s" for level, (rate, load) in run.items()), flush=True)
    print(f"\n{'level':8}{'build':7}{'fps':>8}{'CPU s a second':>17}{'CPU ms a frame':>17}")
    for level in args.levels:
        for name, runs in results.items():
            rate = statistics.mean(run[level][0] for run in runs)
            load = statistics.mean(run[level][1] for run in runs)
            print(f"{level:8}{name:7}{rate:8.1f}{load:17.2f}{1000 * load / rate:17.2f}")


if __name__ == "__main__":
    sys.exit(main())
