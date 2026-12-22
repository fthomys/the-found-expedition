"""Play levels for a while and say whether their music goes on, without listening.

    python tools/music.py                          a100, twice on every disc
    python tools/music.py usa a100 a05 --play 60   a minute in each on one disc
    python tools/music.py a100 a100 a100 --jobs 9 --threads 12
                                                   nine programs on 12 threads: faults between
                                                   threads show only on a computer this busy

The toolkit writes what the music's voice plays to a file, which is looked at every
second. A run fails when the level does not load, the game stops answering, or nothing
new comes for longer than --gap seconds. A change of level is a silence as well: Harry
can die or leave meanwhile. build/runs/music/ holds the logs and music.raw, 16 bits
stereo at the stream's rate. The game has no window and is muted.
"""

import argparse
import ctypes
import os
import sys
import threading
import time
from pathlib import Path

from levels import Session
from resource_names import name_hash
from run import unpacked
from script_functions import VERSIONS, Program

ROOT = Path(__file__).resolve().parent.parent
MUSIC_VOICE = 116   # docs/game-notes/sound.md


def pin(process, threads):
    """Let the program run on the first `threads` processors only."""
    if sys.platform == "win32":
        kernel32 = ctypes.WinDLL("kernel32")
        kernel32.SetProcessAffinityMask.argtypes = [ctypes.c_void_p, ctypes.c_size_t]
        kernel32.SetProcessAffinityMask(int(process._handle), (1 << threads) - 1)
    elif hasattr(os, "sched_setaffinity"):
        os.sched_setaffinity(process.pid, range(threads))


def is_sound(data):
    """A voice that hangs repeats one value; music moves."""
    return len(set(data[:len(data) // 4 * 4:4])) > 8


def listen(recording, session, seconds):
    """Play and watch the file grow: the longest time without music, and when it was last heard."""
    player = threading.Thread(target=session.play, args=(seconds,))
    began = heard = time.monotonic()
    longest, at = 0, recording.stat().st_size
    player.start()
    while player.is_alive():
        time.sleep(1)
        with open(recording, "rb") as file:
            file.seek(at)
            data = file.read()
        at += len(data)
        now = time.monotonic()
        longest = max(longest, now - heard)
        if is_sound(data):
            heard = now
    return longest, heard - began


def play(number, version, level, args, failed):
    folder = ROOT / "build" / "runs" / "music" / f"{number}-{version}-{level}"
    recording = folder / "music.raw"
    env = {"RECOMP_APU_VOICE_DUMP": MUSIC_VOICE, "RECOMP_APU_VOICE_DUMP_FILE": recording,
           **dict(pair.split("=", 1) for pair in args.env)}
    session = Session(version, folder, Program(ROOT / "orig" / version / "default.xbe"), env=env, shots=False)
    if args.threads:
        pin(session.process, args.threads)
    name = f"{version:8} {level:6}"
    if not (session.begin_game() and session.load(name_hash(level))):
        session.close()
        print(f"{name} BAD  did not load", flush=True)
        failed.append(name)
        return
    longest, last = listen(recording, session, args.play)
    answers = session.ask("GetCurLevel") is not None
    session.close()
    bad = not answers or longest > args.gap
    print(f"{name} {'BAD' if bad else 'ok':4} longest time without music {longest:.0f} s, last heard after {last:.0f} s"
          + ("" if answers else ", the game no longer answers"), flush=True)
    if bad:
        failed.append(name)


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("names", nargs="*", metavar="DISC or LEVEL")
    parser.add_argument("--play", type=float, default=30, help="seconds in each level")
    parser.add_argument("--gap", type=int, default=6, help="longest silence that is still fine")
    parser.add_argument("--jobs", type=int, default=6, help="programs at once")
    parser.add_argument("--threads", type=int, help="processors all programs share (default: every one)")
    parser.add_argument("--env", action="append", default=[], metavar="NAME=VALUE")
    args = parser.parse_args()
    discs = [name for name in args.names if name in VERSIONS] or unpacked()
    levels = [name for name in args.names if name not in VERSIONS] or ["a100", "a100"]

    wanted = [(disc, level) for level in levels for disc in discs]
    places, failed = threading.Semaphore(args.jobs), []

    def work(number, disc, level):
        with places:
            play(number, disc, level, args, failed)

    threads = [threading.Thread(target=work, args=(number, *one)) for number, one in enumerate(wanted)]
    for thread in threads:
        thread.start()
        time.sleep(0.2)
    for thread in threads:
        thread.join()
    print(f"\n{len(wanted) - len(failed)} of {len(wanted)} runs as they should be")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
