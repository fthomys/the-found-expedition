"""Go through the launcher's pages about texture packs without showing a window.

    python tools/packs_test.py                 every case, side by side, half a minute
    python tools/packs_test.py delete          only this one

`delete` finds a pack from an older version through the line on the first page, keeps it at the
question, then deletes it; the other packs have to stay, and so has a folder elsewhere that it links to. `refresh` brings a
pack with some older textures up to date with the real upscaler (what it needs is fetched as in
tools/remaster_test.py) and leaves with OK. `none` looks at the page without any pack. Scratch folders and pictures are
in build/packs-test/, in German and English.
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor

from launcher_pictures import LANGUAGES, prepared_home
from remaster_test import FILES, fetch, serve
from run import ROOT, read_bmp, version_here, write_png

OUT = ROOT / "build" / "packs-test"
OLDER, UNFINISHED, OWN = "Remaster UltraSharp", "Remaster Remacri", "Eigene Bilder, die einen sehr langen Namen haben"
LACKS, OLD_ONES = 40, 60
HINT, FIRST_ROW = "click 560 358", "click 560 128"
COUNTED = ["until pack", "wait 2500"]


def keys(*names):
    return [step for name in names for step in (f"key {name}", "wait 150")]


def make_packs(user, version, begun):
    """One from the remaster's older method, which a cancelled refresh has `begun` to replace or not,
    one it did not finish, and one of the player's own."""
    arc = (ROOT / "orig" / version / "textures.arc").read_bytes()
    names = [re.sub(r'[<>:"/\\|?*]', "_", m[1].decode("latin-1")) for m in re.finditer(rb"TXFL([^\0]{1,63})\0", arc)]
    names = sorted(set(names))
    for pack, lacks in ((OLDER, 0), (UNFINISHED, LACKS)):
        folder = user / "Texture packs" / pack
        folder.mkdir(parents=True)
        for name in names[lacks:]:
            (folder / f"{name}.png").touch()
    if begun:
        since = time.time() - 1000
        for name in names[:OLD_ONES]:
            os.utime(user / "Texture packs" / OLDER / f"{name}.png", (since - 1000, since - 1000))
        (user / "Texture packs" / OLDER / "remaster.txt").write_text(f"method 2 since {int(since * 1e9)}\n", encoding="ascii")
    (user / "Texture packs" / UNFINISHED / "remaster.txt").write_text("method 2 since 0\n", encoding="ascii")
    elsewhere = user / "Elsewhere"
    elsewhere.mkdir()
    (elsewhere / "keep.png").touch()
    link = user / "Texture packs" / OLDER / "link"
    if sys.platform == "win32":     # a junction needs no rights, a symbolic link does
        subprocess.run(["cmd", "/c", "mklink", "/J", str(link), str(elsewhere)], check=True, stdout=subprocess.DEVNULL)
    else:
        link.symlink_to(elsewhere, target_is_directory=True)
    own = user / "Texture packs" / OWN / "jungle"
    own.mkdir(parents=True)
    (own / "a_jj_rock.png").write_bytes(bytes(3 << 20))


def go(case, language, steps, version, url="http://127.0.0.1:9"):
    folder = OUT / f"{case}-{language}"
    shutil.rmtree(folder, ignore_errors=True)
    prepared_home(folder / "home", version)
    os.link(ROOT / "orig" / version / "textures.arc", folder / "home" / "orig" / version / "textures.arc")
    user = folder / "user"
    user.mkdir()
    (user / "settings.ini").write_text(f"launcher-language = {LANGUAGES[language]}\ntexture-packs = 1\n", encoding="utf-8")
    if case != "none":
        make_packs(user, version, case == "refresh")
    lines = [f"shot {folder.as_posix()}/{step[5:]}.bmp" if step.startswith("shot ") else step for step in steps]
    (folder / "script.txt").write_text("\n".join(["until main", "wait 400", *lines, "wait 200", "quit", ""]), encoding="utf-8")
    program = ROOT / "build" / "release" / "bin" / ("the-found-expedition" + (".exe" if sys.platform == "win32" else ""))
    environment = {**os.environ, "FE_HIDE_WINDOW": "1", "RECOMP_MUTE": "1", "FE_UPSCALER_URL": url, "FE_UPDATE_URL": url,
                   "FE_LAUNCHER_SCRIPT": str(folder / "script.txt")}
    subprocess.run([program, "--user-dir", user, "--home", folder / "home"], env=environment, timeout=170,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for shot in folder.glob("*.bmp"):
        write_png(shot.with_suffix(".png"), *read_bmp(shot))
        shot.unlink()
    log = (user / "the-found-expedition.log").read_text(encoding="utf-8", errors="replace")
    settings = (user / "settings.ini").read_text(encoding="utf-8")
    return user / "Texture packs", log, int(re.search(r"^texture-packs = (\d+)", settings, re.M)[1])


def case_delete(language, version):
    packs, log, chosen = go("delete", language, [
        "shot 1-main", HINT, *COUNTED, "shot 2-pack",
        *keys(*["Tab"] * 2, "Return"), "shot 3-only-this",               # of all packs only this one
        *keys(*["Tab"] * 2, "Return"), "until delete", "shot 4-question",
        *keys("Return"), "until pack", "wait 200",                        # kept: on a new page the first is marked
        *keys(*["Tab"] * 3, "Return"), "until delete", *keys("Tab", "Return"),
        "until packs", "wait 2500", "shot 5-packs", FIRST_ROW, "until pack", "wait 300", "shot 6-own"], version)
    left = {folder.name: sum(1 for _ in folder.rglob("*.png")) for folder in packs.iterdir()}
    return (set(left) == {UNFINISHED, OWN} and left[OWN] == 1 and left[UNFINISHED] > 1000 and chosen == 0
            and (packs.parent / "Elsewhere" / "keep.png").exists() and f"texture pack {OLDER}: deleted" in log), (left, chosen)


def case_refresh(language, version):
    server = serve(FILES)
    packs, log, chosen = go("refresh", language, [
        "click 546 392", "wait 200", "click 566 238", "until textures", "wait 200", *keys("Tab", "Tab", "Return"),
        "until packs", "wait 2500", "shot 1-packs", "click 560 248", "until pack", "wait 300", "shot 2-pack",
        *keys("Tab", "Return"), "until remaster", "until rested", "wait 300", "shot 3-ready", *keys("Return"), "wait 300",
        "until rested", "wait 400", "shot 4-done", *keys("Return"), "until main", "wait 1200", "shot 5-main"], version, server)
    made = sum(1 for file in (packs / OLDER).glob("*.png") if file.stat().st_size)
    asked = re.search(r"\] (\d+) textures to make, (\d+) of them once more", log)
    return (asked and 0 < made <= int(asked[1]) and asked[1] == asked[2] and "is complete" in log and chosen > 1), (made, asked and asked[0], chosen)


def case_none(language, version):
    packs, log, chosen = go("none", language, ["click 546 392", "wait 200", "click 566 238", "until textures", "wait 200",
                                               "shot 1-textures", *keys("Tab", "Tab", "Return"), "until packs", "wait 200",
                                               "shot 2-packs", "key Escape", "until textures"], version)
    return not packs.exists() or not any(packs.iterdir()), chosen


CASES = {"delete": case_delete, "refresh": case_refresh, "none": case_none}


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("cases", nargs="*", metavar="CASE", help=", ".join(CASES))
    parser.add_argument("--version", default=version_here())
    args = parser.parse_args()
    if unknown := [case for case in args.cases if case not in CASES]:
        parser.error(f"no case {unknown[0]}")
    wanted = [(case, language) for case in args.cases or CASES for language in sorted(LANGUAGES)
              if case != "refresh" or language == "de"]
    if any(case == "refresh" for case, _ in wanted):
        fetch()
    with ThreadPoolExecutor(3) as pool:
        runs = [(case, language, pool.submit(CASES[case], language, args.version)) for case, language in wanted]
        good = True
        for case, language, run in runs:
            as_it_should, seen = run.result()
            good &= bool(as_it_should)
            print(f"{case} {language}: {'as it should be' if as_it_should else f'WRONG: {seen}'}")
    sys.exit(not good)


if __name__ == "__main__":
    main()
