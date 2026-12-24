"""What moves in the launcher, tried without showing a window.

    python tools/launcher_motion.py              all of it, half a minute; pictures in build/launcher-motion/
    python tools/launcher_motion.py grove        only one of them

`sway` moves the pointer from corner to corner and measures how far things that are printed on the papers and
things the launcher writes on them move: it has to be the same. `grove` goes up to a page, on to the next one and
back, and puts what is seen on the way beside each other in grove/sheet.png: afterwards the table has to be as it
was. `dive` starts the real game and takes pictures of
the way down to the cross. `flight` says how many different pictures of the way up to the jungle and back are seen and how long
one of them stands at most. `idle` says how much of the processor table and boards take and how long it is until the table is seen.
Needs Pillow and numpy, and for `dive` a disc that is ready in orig/ and gen/.
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor

import numpy as np
from PIL import Image

from launcher_pictures import NAME
from run import ROOT, read_bmp, version_here, write_png

OUT = ROOT / "build" / "launcher-motion"
PROGRAM = ROOT / "build" / "release" / "bin" / f"{NAME}{'.exe' if sys.platform == 'win32' else ''}"
VERSIONS = ["germany", "europe", "usa", "france"]
# In design pixels: what is printed on a paper, and beside it what is written there.
PAIRS = {"notebook": ((660, 530, 960, 600), (670, 630, 890, 665)), "postcard": ((370, 888, 415, 930), (105, 925, 215, 985))}


def start(case, steps):
    folder = OUT / case
    shutil.rmtree(folder, ignore_errors=True)
    user = folder / "user"
    user.mkdir(parents=True)
    disc = VERSIONS.index(version_here()) + 1
    (user / "settings.ini").write_text(f"launcher-language = 2\ndisc = {disc}\ndiscord = 0\nwindow-size = 1\nlog-level = 2\n", encoding="utf-8")
    lines = [f"shot {folder.as_posix()}/{step[5:]}.bmp" if step.startswith("shot ") else step for step in steps]
    (folder / "script.txt").write_text("\n".join(["until main", "motion", *lines, ""]), encoding="utf-8")
    environment = {**os.environ, "FE_HIDE_WINDOW": "1", "RECOMP_MUTE": "1", "RECOMP_RUMBLE": "0",
                   "FE_LAUNCHER_SCRIPT": str(folder / "script.txt"), "FE_UPDATE_URL": "http://127.0.0.1:9"}
    return folder, subprocess.Popen([PROGRAM, "--user-dir", user, "--home", ROOT], env=environment,
                                    stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def pictures(folder):
    for shot in sorted(folder.glob("*.bmp")):
        write_png(shot.with_suffix(".png"), *read_bmp(shot))
        shot.unlink()


def moved(before, after, box):
    """How far what is in the box went, where it looks most alike."""
    x0, y0, x1, y1 = box
    here = before[y0:y1, x0:x1].ravel()
    best = max((np.corrcoef(here, after[y0 + dy:y1 + dy, x0 + dx:x1 + dx].ravel())[0, 1], dx, dy)
               for dy in range(-14, 15) for dx in range(-18, 19))
    return best[1:]


def sway():
    folder, launcher = start("sway", ["point 5 5", "wait 900", "shot a", "point 1915 1075", "wait 900", "shot b", "wait 100", "quit"])
    launcher.wait(40)
    pictures(folder)
    before, after = (np.asarray(Image.open(folder / f"{name}.png").convert("L").resize((1920, 1080), Image.LANCZOS), float)
                     for name in "ab")
    good = True
    for paper, (printed, written) in PAIRS.items():
        one, other = moved(before, after, printed), moved(before, after, written)
        fine = max(abs(one[0] - other[0]), abs(one[1] - other[1])) <= 3 and one != (0, 0)
        print(f"{paper}: printed {one}, written {other}: {'together' if fine else 'NOT TOGETHER'}")
        good &= fine
    return good


def grove():
    def film(name, count):
        return [step for i in range(count) for step in ("wait 55", f"shot {name}{i:02}")]

    folder, launcher = start("grove", ["point 960 1060", "wait 900", "shot a", "choose ON_GRAPHICS", *film("b", 16), "wait 900", "shot c",
                                       "choose ON_CHEATS", *film("d", 12), "wait 900", "shot e", "choose BACK", *film("f", 12),
                                       "until main", "wait 1200", "shot g", "wait 100", "quit"])
    launcher.wait(40)
    pictures(folder)
    shots = [Image.open(path).convert("RGB") for path in sorted(folder.glob("?*.png"))]
    small = [shot.resize((480, 270), Image.LANCZOS) for shot in shots]
    sheet = Image.new("RGB", (4 * 480, -(-len(small) // 4) * 270))
    for i, shot in enumerate(small):
        sheet.paste(shot, (i % 4 * 480, i // 4 * 270))
    sheet.save(folder / "sheet.png")
    before, up, after = (np.asarray(small[i], float) for i in (0, 17, -1))
    # The lamp flickers, so one of them may be darker as a whole.
    away, high = (np.abs(before * (before * other).sum() / (before ** 2).sum() - other).mean() for other in (after, up))
    fine = away < 4 < high
    print(f"up to the grove and back: {'the table is as it was' if fine else f'NOT AS IT WAS, {away:.1f} of {high:.1f}'}")
    return fine


def dive():
    """The game is ended by its number: it is the launcher's only child."""
    folder, launcher = start("dive", ["wait 800", "choose PLAY", *[step for i in range(1, 5) for step in ("wait 230", f"shot {i}")], "wait 60000"])
    try:
        time.sleep(9)
        log = (folder / "user" / f"{NAME}.log").read_text(encoding="utf-8", errors="replace")
        pictures(folder)
        game, seen = "[BOOT] " in log, len(list(folder.glob("*.png")))
    finally:
        if sys.platform == "win32":
            subprocess.run(["taskkill", "/PID", str(launcher.pid), "/T", "/F"], capture_output=True)
        else:
            subprocess.run(["pkill", "-P", str(launcher.pid)])
            launcher.kill()
    after = re.search(r"the game was there (\d+) ms after the way down", log)
    for shown, count, took, wait in re.findall(r"dive: (\d+) of (\d+) pictures in (\d+) ms, one stood for (\d+) ms", log):
        print(f"dive: {shown} of {count} pictures in {took} ms, {1000 * int(shown) / int(took):.0f} a second, none stood longer than {wait} ms")
    print(f"the game {'came up' if game else 'DID NOT COME UP'} behind the dive, {seen} of 4 pictures of it, "
          f"{f'its window {after[1]} ms after the end' if after else 'ITS WINDOW DID NOT WAIT'}")
    return bool(game and seen == 4 and after)


def flight():
    folder, launcher = start("flight", ["wait 1500", *["choose ON_GRAPHICS", "until settings", "wait 1500", "choose BACK", "until main", "wait 1500"] * 2, "quit"])
    launcher.wait(40)
    log = (folder / "user" / f"{NAME}.log").read_text(encoding="utf-8", errors="replace")
    found = [tuple(map(int, line)) for line in re.findall(r"flight: (\d+) of (\d+) pictures in (\d+) ms, one stood for (\d+) ms", log)]
    for seen, count, took, wait in found:
        print(f"flight: {seen} of {count} pictures in {took} ms, {1000 * seen / max(took, 1):.0f} a second, none stood longer than {wait} ms")
    return len(found) == 4 and all(seen > .8 * count and wait <= 34 for seen, count, _, wait in found)


def idle():
    def used():
        if sys.platform != "win32":
            return sum(map(int, open(f"/proc/{launcher.pid}/stat").read().split()[13:15])) / os.sysconf("SC_CLK_TCK")
        command = f"(Get-Process -Id {launcher.pid}).CPU.ToString([cultureinfo]::InvariantCulture)"
        return float(subprocess.run(["powershell", "-NoProfile", "-Command", command], capture_output=True, text=True).stdout)

    folder, launcher = start("idle", ["wait 5500", "choose ON_GRAPHICS", "until settings", "wait 6000", "quit"])
    shares = []
    for rest in (2, 3):
        time.sleep(rest)
        begin, before = time.monotonic(), used()
        time.sleep(2.5)
        shares.append((used() - before) / (time.monotonic() - begin))
    launcher.wait(20)
    log = (folder / "user" / f"{NAME}.log").read_text(encoding="utf-8", errors="replace").splitlines()
    clock = [sum(float(part) * unit for part, unit in zip(line[:12].split(":"), (3600, 60, 1)))
             for line in (log[0], next(line for line in log if "drawing " in line))]
    print(f"{100 * shares[0]:.0f} % of one core for the table, {100 * shares[1]:.0f} % for the boards at about 60 pictures a second, "
          f"the table is there after {clock[1] - clock[0]:.2f} s")
    return max(shares) < 0.15


CASES = {"sway": sway, "grove": grove, "dive": dive, "flight": flight, "idle": idle}
# These measure time and run alone.
ALONE = ("flight", "idle")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("cases", nargs="*", metavar="CASE", help=", ".join(CASES))
    args = parser.parse_args()
    if unknown := [case for case in args.cases if case not in CASES]:
        parser.error(f"no case {unknown[0]}")
    wanted = args.cases or list(CASES)
    with ThreadPoolExecutor(2) as pool:
        good = list(pool.map(lambda case: CASES[case](), [case for case in wanted if case not in ALONE]))
    return not all(good + [CASES[case]() for case in wanted if case in ALONE])


if __name__ == "__main__":
    sys.exit(main())
