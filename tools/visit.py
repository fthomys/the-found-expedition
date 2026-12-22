"""Open the game in a window at a level, for a person to look at it there.

    python tools/visit.py a55                          the level, with a copy of the player's settings
    python tools/visit.py c09 --give torch             and a thing in Harry's inventory
    python tools/visit.py a05 --pack Remaster          with a texture pack of the player's, F9 switches it off
    python tools/visit.py c09 --record                 each second's draws in build/runs/visit/batches.txt
    python tools/visit.py usa c09 --arg=--gpu --arg=direct3d12      another disc than the one played
    python tools/visit.py F5C60CE9                     a level whose name is not known, by its hash
    python tools/visit.py c09 --hidden                 no window, for trying the tool itself

It plays a copy of the program and the disc's library, so that both can be built meanwhile.
It goes past the title to a new game, jumps there with the game's LoadLevel, says "ready"
and waits until the window is closed. Saves go to build/runs/visit-user; the player's
settings.ini is copied there and only read. While it runs, tools/call.py sends more calls,
such as putting the torch away. What Harry can hold is in docs/game-notes/harry.md.
"""

import argparse
import os
import re
import shutil
import sys
import time
from pathlib import Path

from levels import Session
from resource_names import name_hash
from run import ROOT, append_line, player_folder, take_version
from script_functions import Program

FOLDER = ROOT / "build" / "runs" / "visit"


def link(source, target):
    try:
        os.link(source, target)
    except OSError:  # another drive
        shutil.copyfile(source, target)


def take_packs(names, user):
    """Only these packs, all of them switched on."""
    for name in names:
        source = player_folder() / "Texture packs" / name
        if not source.is_dir():
            sys.exit(f"no texture pack {name} in {source.parent}")
        shutil.copytree(source, user / "Texture packs" / name, copy_function=link)
    path = user / "settings.ini"
    text = path.read_text(encoding="utf-8") if path.is_file() else ""
    text = re.sub(r"(?m)^(texture-packs|original-picture) *=.*\n?", "", text)
    path.write_text(text.rstrip("\n") + "\ntexture-packs = 1\noriginal-picture = 0\n", encoding="utf-8")


def copies(version):
    """The program and the library as they are now, in a folder of their own."""
    folder = ROOT / "build" / "runs" / "visit-program"
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir(parents=True)
    program = "the-found-expedition" + (".exe" if sys.platform == "win32" else "")
    library = "game" + {"win32": ".dll", "darwin": ".dylib"}.get(sys.platform, ".so")
    return (Path(shutil.copy2(ROOT / "build" / "release" / "bin" / program, folder)),
            Path(shutil.copy2(ROOT / "gen" / version / library, folder)))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("words", nargs="+", metavar="[VERSION] LEVEL", help="the level's name, such as c09")
    parser.add_argument("--give", action="append", default=[], metavar="THING", help="torch, tnt, sling and the rest")
    parser.add_argument("--pack", action="append", default=[], metavar="NAME", help="one of the player's texture packs")
    parser.add_argument("--record", action="store_true", help="FE_GPU_BATCHES and a picture each second")
    parser.add_argument("--hidden", action="store_true")
    parser.add_argument("--arg", action="append", default=[], metavar="OPTION", help="an option for the program")
    args = parser.parse_args()
    args.version, rest = take_version(args.words)
    if len(rest) != 1:
        parser.error("name one level")
    args.level = rest[0]

    user = ROOT / "build" / "runs" / "visit-user"
    shutil.rmtree(user, ignore_errors=True)
    user.mkdir(parents=True)
    settings = player_folder() / "settings.ini"
    if settings.is_file():
        shutil.copyfile(settings, user / "settings.ini")
    if args.pack:
        take_packs(args.pack, user)
    environment = {"FE_GPU_BATCHES": FOLDER / "batches.txt"} if args.record else {}
    if args.hidden:
        environment["FE_HIDE_WINDOW"] = "1"
        args.arg.append("--mute")
    program, library = copies(args.version)
    xbe = Program(ROOT / "orig" / args.version / "default.xbe")
    # The second --user-dir wins over the one of the session, which it empties first.
    session = Session(args.version, FOLDER, xbe, ["--user-dir", str(user), "--library", str(library), *args.arg],
                      environment, program, hidden=False, shots=args.record)
    try:
        if not session.begin_game():
            sys.exit(f"never reached a level, see {FOLDER / 'run.log'}")
        if not session.load(name_hash(args.level)):
            sys.exit(f"{args.level} did not load, see {FOLDER / 'run.log'}")
        # The level's start sets up Harry's inventory; what comes before that is lost.
        time.sleep(4)
        for thing in args.give:
            append_line(session.calls, xbe.encode_call(f"HarryAddInventoryItem:{thing}"))
        print("ready", flush=True)
        session.process.wait()
    finally:
        session.close()


if __name__ == "__main__":
    main()
