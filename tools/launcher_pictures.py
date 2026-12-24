"""Pictures of the launcher's pages, with a newer version on offer.

    python tools/launcher_pictures.py                      every page in both languages, into build/launcher-pictures/
    python tools/launcher_pictures.py --language de main   only these

A server on this computer stands in for GitHub (FE_UPDATE_URL), as in tools/update_test.py, and a few lines of
Python for the translator, so no disc is touched. The launcher runs as a package with a window nobody sees. The
discs in orig/ are linked into a scratch home, never copied; the player's folders are not touched. `main` has three
of the discs and the saved games of --saves, a folder like `Saved games`. --software draws without the graphics
card, --direct3d12 not with Vulkan.
"""

import argparse
import os
import platform
import shutil
import subprocess
import sys
import time
import venv
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from run import ROOT, read_bmp, unpacked, write_png
from update_test import NAME, OLD, GitHub

OUT = ROOT / "build" / "launcher-pictures"
LANGUAGES = {"en": 1, "de": 2}
LIBRARY = {"win32": "game.dll", "darwin": "game.dylib"}.get(sys.platform, "game.so")
SETTINGS = ["choose SOUND", "until settings"]
IMPORT = ["answer SAVE", "choose SAVES", "until saves", "choose IMPORT"]
# From the first page to each picture. PICTURE and so on are names in runtime/launcher/texts.h.
PAGES = {
    "welcome": [], "main": [], "hover": ["point 1500 360", "wait 700"],
    "graphics": ["choose ON_GRAPHICS", "until settings", "point 1500 380"], "display": [*SETTINGS, "choose ON_DISPLAY"],
    "effects": [*SETTINGS, "choose ON_EFFECTS"], "sound": ["choose SOUND", "until settings"],
    "controls": ["choose CONTROLS", "until settings"], "game": [*SETTINGS, "choose ON_GAME"],
    "keys": ["choose CONTROLS", "until settings", "choose KEYS", "until keys", "point 1500 300"],
    "keys-changed": ["choose CONTROLS", "until settings", "choose KEYS", "until keys", "choose KEYS_ACT", "wait 200", "click 1700 200",
                     "wait 200", "key G", "wait 200", "click 1400 290", "wait 300"],
    "keys-items": ["choose CONTROLS", "until settings", "choose KEYS", "until keys", "choose KEYS_ITEMS"],
    "pad": ["controller xbox", "choose CONTROLS", "until settings", "choose KEYS", "until keys", "choose KEYS_PAD", "wait 300",
            "choose Strike", "wait 200", "pad rightshoulder", "wait 200", "choose Sneak", "wait 300"],
    "pad-playstation": ["controller playstation", "choose CONTROLS", "until settings", "choose KEYS", "until keys",
                        "choose KEYS_PAD_ITEMS", "wait 300"],
    "pad-none": ["choose CONTROLS", "until settings", "choose KEYS", "until keys", "choose KEYS_PAD", "wait 300"],
    "mouse": ["choose CONTROLS", "until settings", "choose KEYS", "until keys", "choose KEYS_MOUSE", "point 1500 380"],
    "cheats": [*SETTINGS, "choose ON_CHEATS"], "system": ["choose TOOLS", "until tools", "choose SYSTEM", "until settings"],
    "saves": ["choose SAVES", "until saves"], "backups": ["choose SAVES", "until saves", "choose BACKUPS", "until pick"],
    "tools": ["choose TOOLS", "until tools"], "textures": ["choose TOOLS", "until tools", "choose TEXTURES_PAGE", "until textures"],
    "remaster": ["choose TOOLS", "until tools", "choose TEXTURES_PAGE", "until textures", "choose REMASTER", "until remaster"],
    "packs": ["choose TOOLS", "until tools", "choose PACKS", "until packs"],
    "pick": [*IMPORT, "until pick"], "place": [*IMPORT, "until pick", "key Tab", "key Return", "until saves", "point 1000 330"],
    "error": ["answer nothing.iso", "choose TOOLS", "until tools", "choose ADD", "until error"],
    "files": ["controller xbox", "choose TOOLS", "until tools", "choose ADD", "until files", "wait 300"],
    "keyboard": ["key Tab", "key Tab", "key Tab"],
    "controller": ["controller xbox", "wait 300", "pad dpright"],
    "controller-xbox": ["controller xbox", "choose ON_GRAPHICS", "until settings", "wait 300", "pad dpdown"],
    "controller-playstation": ["controller playstation", "choose TOOLS", "until tools", "wait 300", "pad rightshoulder", "until textures", "pad dpdown"],
    "controller-nintendo": ["controller nintendo", "choose SAVES", "until saves", "wait 300", "pad dpdown"], "update": ["choose INSTALL", "until update", "wait 900"],
    "prepare": ["choose TOOLS", "until tools", "choose PREPARE_AGAIN", "until prepare", "wait 700"],
}


# What stands in for the translator: Python under its name, which takes its first argument, "prepare", for a script.
PREPARE = """import sys
if "--again" not in sys.argv:
    sys.exit(print("@error no-file"))
print("@disc germany\\n@step compile\\n@progress 0.62 130", flush=True)
sys.stdin.read()
"""


def stand_in(folder):
    venv.create(folder)
    made = folder / ("Scripts/python.exe" if sys.platform == "win32" else "bin/python")
    (folder / "bin").mkdir(exist_ok=True)
    shutil.copy2(made, folder / "bin" / f"recomp{made.suffix}", follow_symlinks=False)


def offered(folder):
    """A file named as the package of this system is, which the launcher never fetches here."""
    machine = "arm64" if platform.machine().lower() in ("arm64", "aarch64") else "x86_64"
    system = {"win32": f"windows-{machine}-setup.exe", "darwin": f"macos-{machine}.dmg"}
    path = folder / f"{NAME}-new-{system.get(sys.platform, f'linux-{machine}.tar.gz')}"
    path.write_bytes(b"not fetched" * 100000)
    return path


def prepared_home(home, *versions):
    """A home in which the launcher finds these discs ready, or every one, made of links to the real files."""
    for version in versions or unpacked():
        for part, name in (("gen", LIBRARY), ("orig", "default.xbe")):
            source = ROOT / part / version / name
            if not source.exists():
                sys.exit(f"{source} is missing: prepare {version} first")
            (home / part / version).mkdir(parents=True)
            os.link(source, home / part / version / name)


def picture(program, github, language, name, saves, software, direct3d12):
    folder, first = OUT / f"{name}-{language}", "welcome" if name == "welcome" else "main"
    user, script, shot = folder / "user", folder / "script.txt", OUT / f"{name}-{language}.bmp"
    user.mkdir(parents=True)
    if first == "main":
        prepared_home(folder / "home", *[version for version in unpacked() if version != "france"])
        if saves:
            shutil.copytree(saves, user / "Saved games")
    (user / "settings.ini").write_text(f"launcher-language = {LANGUAGES[language]}\ndisc = 1\ngraphics = {2 * direct3d12}\n", encoding="utf-8")
    save = next(iter(sorted(saves.glob("*.sav"))), None) if saves else None
    steps = [step.replace("SAVE", str(save.resolve())) if step == "answer SAVE" else step for step in PAGES[name]]
    script.write_text("\n".join([f"until {first}", "until looked", "wait 300", *steps, "wait 200",
                                 f"shot {shot.as_posix()}", "wait 300", "quit", ""]), encoding="utf-8")
    (folder / "prepare").write_text(PREPARE, encoding="utf-8")
    elsewhere = str(folder / "elsewhere")
    environment = {**os.environ, "FE_UPDATE_URL": github.url, "FE_HIDE_WINDOW": "1", "RECOMP_MUTE": "1",
                   "FE_LAUNCHER_SCRIPT": str(script), "LOCALAPPDATA": elsewhere, "XDG_DATA_HOME": elsewhere}
    if software or sys.platform not in ("win32", "darwin"):
        environment["SDL_RENDER_DRIVER"] = "software"
    if sys.platform not in ("win32", "darwin"):
        environment["SDL_VIDEO_DRIVER"] = "dummy"
    done = subprocess.run([program, "--user-dir", user, "--home", folder / "home"], env=environment, timeout=60, cwd=folder,
                          capture_output=True, text=True, encoding="utf-8", errors="replace")
    if not shot.exists():
        return f"no picture of {name} in {language}:\n{done.stdout[-600:]}\n{done.stderr[-600:]}"
    write_png(shot.with_suffix(".png"), *read_bmp(shot))
    shot.unlink()
    print(shot.with_suffix(".png"), flush=True)
    return None


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("pages", nargs="*", metavar="PAGE", help=", ".join(PAGES))
    parser.add_argument("--language", choices=sorted(LANGUAGES), action="append")
    parser.add_argument("--saves", type=Path)
    parser.add_argument("--software", action="store_true")
    parser.add_argument("--direct3d12", action="store_true")
    args = parser.parse_args()
    if unknown := [page for page in args.pages if page not in PAGES]:
        parser.error(f"no page {unknown[0]}")
    built = ROOT / "build" / "release" / "bin" / f"{NAME}{'.exe' if sys.platform == 'win32' else ''}"
    if not built.exists():
        sys.exit("Build the program first: python tools/build.py --program")

    shutil.rmtree(OUT, ignore_errors=True)
    package = OUT / "package"
    package.mkdir(parents=True)
    program = package / built.name
    shutil.copy2(built, program)
    # Only a package asks GitHub, and this one is older than what the stand-in offers.
    (package / "version.txt").write_text(OLD + "\n", encoding="utf-8")
    stand_in(package / "translator")
    github = GitHub(offered(OUT))
    github.seconds = 6
    begin = time.monotonic()
    with ThreadPoolExecutor(4) as pool:
        jobs = [pool.submit(picture, program, github, language, page, args.saves, args.software, args.direct3d12)
                for page in args.pages or PAGES for language in args.language or sorted(LANGUAGES)]
        problems = [problem for job in jobs if (problem := job.result())]
    github.shutdown()
    print(f"{len(jobs) - len(problems)} pictures in {time.monotonic() - begin:.0f} s")
    return "\n".join(problems) or 0


if __name__ == "__main__":
    sys.exit(main())
