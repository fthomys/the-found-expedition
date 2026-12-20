"""Open the game in a window at a level, for a person to look at it there.

    python tools/visit.py germany a55                  the level, with a copy of the player's settings
    python tools/visit.py germany c09 --give torch     and a thing in Harry's inventory
    python tools/visit.py usa c09 --record             each second's draws in build/runs/visit/batches.txt
    python tools/visit.py usa c09 --arg=--gpu --arg=direct3d12
    python tools/visit.py usa c09 --hidden             no window, for trying the tool itself

It goes past the title to a new game, jumps there with the game's LoadLevel, says "ready"
and waits until the window is closed. Saves go to build/runs/visit-user; the player's
settings.ini is copied there and only read. While it runs, tools/call.py sends more calls,
such as putting the torch away. What Harry can hold is in docs/game-notes.md#harry.
"""

import argparse
import os
import shutil
import sys
from pathlib import Path

from levels import Session
from resource_names import name_hash
from run import ROOT, append_line
from script_functions import VERSIONS, Program

FOLDER = ROOT / "build" / "runs" / "visit"


def player_folder():
    """Where the program keeps a player's settings, as runtime/options.c says."""
    if sys.platform == "win32":
        return Path(os.environ.get("LOCALAPPDATA", ".")) / "The Found Expedition"
    if sys.platform == "darwin":
        return Path.home() / "Library" / "Application Support" / "The Found Expedition"
    data = os.environ.get("XDG_DATA_HOME") or str(Path.home() / ".local" / "share")
    return Path(data) / "the-found-expedition"


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("version", choices=VERSIONS)
    parser.add_argument("level", help="its name, such as c09")
    parser.add_argument("--give", action="append", default=[], metavar="THING", help="torch, tnt, sling and the rest")
    parser.add_argument("--record", action="store_true", help="FE_GPU_BATCHES and a picture each second")
    parser.add_argument("--hidden", action="store_true")
    parser.add_argument("--arg", action="append", default=[], metavar="OPTION", help="an option for the program")
    args = parser.parse_args()

    user = ROOT / "build" / "runs" / "visit-user"
    shutil.rmtree(user, ignore_errors=True)
    user.mkdir(parents=True)
    settings = player_folder() / "settings.ini"
    if settings.is_file():
        shutil.copyfile(settings, user / "settings.ini")
    environment = {"FE_GPU_BATCHES": FOLDER / "batches.txt"} if args.record else {}
    if args.hidden:
        environment["FE_HIDE_WINDOW"] = "1"
        args.arg.append("--mute")
    xbe = Program(ROOT / "orig" / args.version / "default.xbe")
    # The second --user-dir wins over the one of the session, which it empties first.
    session = Session(args.version, FOLDER, xbe, ["--user-dir", str(user), *args.arg], environment,
                      hidden=False, shots=args.record)
    try:
        if not session.begin_game():
            sys.exit(f"never reached a level, see {FOLDER / 'run.log'}")
        if not session.load(name_hash(args.level)):
            sys.exit(f"{args.level} did not load, see {FOLDER / 'run.log'}")
        for thing in args.give:
            append_line(session.calls, xbe.encode_call(f"HarryAddInventoryItem:{thing}"))
        print("ready", flush=True)
        session.process.wait()
    finally:
        session.close()


if __name__ == "__main__":
    main()
