"""The launcher with a controller, tried without showing a window.

    python tools/launcher_pad.py              all of it, some seconds
    python tools/launcher_pad.py walk --map   only one of them, and what lies next to what

The controller is made by SDL inside the launcher, so its buttons take the way of a real one; those at the computer
are left out. `walk` goes over pages at random with the directions and compares what it saw with what Tab reaches:
from each entry there has to be a way to each other one. `buttons` tries what every button does, the stick, a
direction that is held, and that keys and mouse take over again. `files` chooses a disc image on the page Files, in
folders made for it. `game` presses Start, waits for the real game and
looks whether the launcher let go of the controller; the game is ended after that. Pictures of the signs on the
boards are in tools/launcher_pictures.py. Needs a disc that is ready in orig/ and gen/.
"""

import argparse
import os
import random
import re
import shutil
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from launcher_motion import PROGRAM, VERSIONS
from launcher_pictures import NAME, PREPARE, prepared_home, stand_in
from run import ROOT, version_here

OUT = ROOT / "build" / "launcher-pad"
LINE = re.compile(r"script: (.*?), on page (\w+), at (.*)")
PAGES = {
    "table": [], "cheats": ["choose ON_GRAPHICS", "until settings", "choose ON_CHEATS"], "tools": ["choose TOOLS", "until tools"],
    "textures": ["choose TOOLS", "until tools", "choose TEXTURES_PAGE", "until textures"],
    "saves": ["choose SAVES", "until saves"],
}
DIRECTIONS = ["dpup", "dpdown", "dpleft", "dpright"]
AT_ONCE = 4     # launchers


def package():
    """The program beside a stand-in for the translator, and a home it can do no harm to."""
    folder = OUT / "package"
    shutil.rmtree(OUT, ignore_errors=True)
    folder.mkdir(parents=True)
    stand_in(folder / "translator")
    prepared_home(OUT / "home", version_here())
    return Path(shutil.copy2(PROGRAM, folder))


def launch(name, steps, program=PROGRAM, home=ROOT):
    folder = OUT / name
    shutil.rmtree(folder, ignore_errors=True)
    user = folder / "user"
    user.mkdir(parents=True)
    disc = VERSIONS.index(version_here()) + 1
    (user / "settings.ini").write_text(f"launcher-language = 1\ndisc = {disc}\ndiscord = 0\nwindow-size = 1\n", encoding="utf-8")
    (folder / "script.txt").write_text("\n".join(["until main", "wait 300", *steps, ""]), encoding="utf-8")
    environment = {**os.environ, "FE_HIDE_WINDOW": "1", "RECOMP_MUTE": "1", "RECOMP_RUMBLE": "0",
                   "FE_LAUNCHER_SCRIPT": str(folder / "script.txt"), "FE_UPDATE_URL": "http://127.0.0.1:9"}
    (folder / "prepare").write_text(PREPARE, encoding="utf-8")
    return user, subprocess.Popen([program, "--user-dir", user, "--home", home], env=environment, text=True, cwd=folder,
                                  encoding="utf-8", errors="replace", stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)


def told(name, steps, *where):
    """Each step with the page and the marked entry before it, and the settings afterwards."""
    user, launcher = launch(name, [*steps, "wait 100", "quit"], *where)
    try:
        said = launcher.communicate(timeout=30)[0]
    except subprocess.TimeoutExpired:
        launcher.kill()
        sys.exit(f"{name} stands still after:\n{launcher.communicate()[0][-400:]}")
    return LINE.findall(said), (user / "settings.ini").read_text(encoding="utf-8")


def reached(ways, start):
    seen, todo = {start}, [start]
    while todo:
        for to in ways.get(todo.pop(), {}).values():
            if to not in seen:
                seen.add(to)
                todo.append(to)
    return seen


def walk(show):
    def go(page):
        dice = random.Random(page)
        steps = [f"pad {dice.choice(DIRECTIONS)}" if dice.random() < 0.7 else "key Tab" for _ in range(800)]
        return told(f"walk-{page}", ["controller xbox", *PAGES[page], "wait 300", *["key Tab"] * 25, *steps])[0]

    good = True
    with ThreadPoolExecutor(AT_ONCE) as pool:
        walked = list(pool.map(go, PAGES))
    for page, lines in zip(PAGES, walked):
        every = {at for step, _, at in lines if step == "key Tab"} - {""}
        ways = {}
        for (step, _, at), (_, _, to) in zip(lines, lines[1:]):
            if step.startswith("pad ") and at:
                ways.setdefault(at, {})[step[6:]] = to
        # A setting has left and right for itself, so from there the shoulders lead to the signs.
        goals = {at for at in every if "Outfit" in reached(ways, at) and at in reached(ways, "Outfit")} if page == "cheats" else every
        missing = {(a, b) for a in every for b in goals - reached(ways, a)}
        fine = len(goals) > 3 and not missing
        print(f"{page}: {len(every)} entries, {f'{len(goals)} of them reached from each' if fine else f'NO WAY: {sorted(missing)[:6]}'}")
        if show:
            for at, to in sorted(ways.items()):
                print(f"    {at}: " + ", ".join(f"{key} {there}" for key, there in sorted(to.items()) if there != at))
        good &= fine
    return good


def judge(name, checks):
    """A check is what it is about, its steps, the page and the entry in the end, and what is in settings.ini then."""
    where = package(), OUT / "home"

    def go(number):
        what, steps, wanted, settings = checks[number]
        lines, kept = told(f"{name}-{number}", [*steps, "wait 60", "wait 1"], *where)
        _, page, at = lines[-3]
        fine = wanted == (page, at) and settings in kept
        return fine, f"{what}: {'yes' if fine else f'NO, on {page} at {at!r}'}"

    with ThreadPoolExecutor(AT_ONCE) as pool:
        results = list(pool.map(go, range(len(checks))))
    print("\n".join(line for _, line in results))
    return all(fine for fine, _ in results)


def buttons(show):
    checks = []

    def check(what, steps, wanted, settings=""):
        checks.append((what, steps, wanted, settings))

    pad, settle = "controller xbox", "wait 60"
    check("a controller marks Play at the start", [pad], ("main", "Play"))
    check("not once the mouse was used", ["point 960 1000", settle, pad], ("main", ""))
    check("the first press only marks", ["point 960 1000", settle, pad, settle, "pad a"], ("main", "Play"))
    picture = [pad, "choose ON_GRAPHICS", "until settings", settle]
    check("a page opens at its first entry", picture, ("settings", "Picture"))
    check("A changes a value", [*picture, "pad a"], ("settings", "Picture"), "render-scale")
    check("left and right stay on a value", [*picture, "pad dpdown", settle, "pad dpright"], ("settings", "Resolution"), "render-scale = 1")
    check("RB turns to the next sign", [*picture, "pad rightshoulder"], ("settings", "Sharpening"))
    check("LB turns back", [*picture, "pad leftshoulder"], ("settings", "Display mode"))
    check("LB stops at the first sign", [*picture, *["pad leftshoulder", settle] * 4], ("settings", "Display mode"))
    check("B leads back to the thing that led there", [*picture, "pad b", "until main"], ("main", "Graphics"))
    check("the pocket knife leads to all settings", [pad, settle, "choose SETTINGS", "until settings", settle], ("settings", "Display mode"))
    check("B does not quit", [*picture, *["pad b", settle] * 4], ("main", "Graphics"))
    check("a short tilt is one step", [*picture, "stick 0 1", "wait 40", "stick 0 0"], ("settings", "Resolution"))
    check("a held one goes on to the end", [*picture, "stick 0 1", "wait 1800", "stick 0 0"], ("settings", "Texture packs"))
    check("held to the side it changes a value once", [*picture, "pad dpdown", settle, "stick 1 0", "wait 1500", "stick 0 0"],
          ("settings", "Resolution"), "render-scale = 1")
    check("the mouse takes over", [*picture, "point 960 1000"], ("settings", ""))
    check("Tab goes on from there", [*picture, "key Tab"], ("settings", "Resolution"))
    prepare = [pad, settle, "choose TOOLS", "until tools", settle, "pad a", "until prepare", "wait 300"]
    check("nothing is marked while a disc is prepared", prepare, ("prepare", ""))
    check("B does not cancel that", [*prepare, "pad b"], ("prepare", "Cancel"))
    check("nor does a second A", [*prepare, "pad a"], ("prepare", "Cancel"))
    check("a third does, and Play is marked", [*prepare, "pad a", settle, "pad a", "until main"], ("main", "Play"))
    return judge("buttons", checks)


def files(show):
    """In a folder with one image, a file of another kind and twelve folders."""
    top = ROOT / "build" / "launcher-pad-files"
    for i in range(1, 13):
        (top / f"Folder {i:02}").mkdir(parents=True, exist_ok=True)
    for name in ("Game.iso", "Letter.txt", "Folder 02/Other.ISO"):
        (top / name).write_bytes(b"not a disc")
    here = [f"folder {top.as_posix()}", "controller xbox", "wait 60", "choose TOOLS", "until tools", "choose ADD", "until files", "wait 200"]

    def down(times):
        return ["pad dpdown", "wait 30"] * times

    turned = [*here, *down(5), "pad dpright", "wait 100"]
    return judge("files", [(*check, "") for check in (
        ("the image is first and marked", here, ("files", "Game.iso")),
        ("a letter is left out", [*here, *down(1)], ("files", "Folder 01")),
        ("A goes into a folder", [*here, *down(2), "pad a", "wait 200"], ("files", "Other.ISO")),
        ("B leads out to that folder", [*here, *down(2), "pad a", "wait 200", "pad b", "wait 200"], ("files", "Folder 02")),
        ("B at the top leaves", [*here, "pad b", "until tools"], ("tools", "Prepare the disc again")),
        ("a long folder is turned over", turned, ("files", "Part of the list")),
        ("and shows what follows", [*turned, *["pad dpup", "wait 30"] * 5], ("files", "Folder 05")),
        ("out of a folder in that part", [*turned, "pad dpup", "wait 30", "pad a", "wait 200", "pad b", "wait 200"], ("files", "Folder 09")),
        ("an empty folder can be left", [*here, *down(1), "pad a", "wait 200", "pad b", "wait 200"], ("files", "Folder 01")),
        ("A takes the image", [*here, "pad a", "until error"], ("error", "Open the log")),
    )])


def game(show):
    user, launcher = launch("game", ["controller xbox", "wait 60", "pad start", "until game", "wait 60000"])
    try:
        time.sleep(9)
        log = (user / f"{NAME}.log").read_text(encoding="utf-8", errors="replace")
    finally:
        if sys.platform == "win32":
            subprocess.run(["taskkill", "/PID", str(launcher.pid), "/T", "/F"], capture_output=True)
        else:
            subprocess.run(["pkill", "-P", str(launcher.pid)])
            launcher.kill()
    fine = "[BOOT] " in log
    print(f"Start {'starts the game' if fine else 'DOES NOT START THE GAME'}")
    return fine


CASES = {"walk": walk, "buttons": buttons, "files": files, "game": game}


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("cases", nargs="*", metavar="CASE", help=", ".join(CASES))
    parser.add_argument("--map", action="store_true", help="say where each direction leads")
    args = parser.parse_args()
    if unknown := [case for case in args.cases if case not in CASES]:
        parser.error(f"no case {unknown[0]}")
    return not all([CASES[case](args.map) for case in args.cases or CASES])


if __name__ == "__main__":
    sys.exit(main())
