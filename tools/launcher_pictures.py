"""Pictures of the launcher's pages, with a newer version on offer.

    python tools/launcher_pictures.py                      every page in both languages, into build/launcher-pictures/
    python tools/launcher_pictures.py --language de main   only these

A server on this computer stands in for GitHub (FE_UPDATE_URL), as in tools/update_test.py,
and the launcher runs as a package with a window nobody sees. The discs in orig/ are linked into a
scratch home, never copied; the player's folders are not touched. `main` has three of the discs and the
saved games of --saves, a folder like `Saved games`. --software draws without the graphics card.
"""

import argparse
import os
import platform
import shutil
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from run import ROOT, read_bmp, unpacked, write_png
from update_test import NAME, OLD, GitHub

OUT = ROOT / "build" / "launcher-pictures"
LANGUAGES = {"en": 1, "de": 2}
LIBRARY = {"win32": "game.dll", "darwin": "game.dylib"}.get(sys.platform, "game.so")
# From the first page to each picture. PICTURE and so on are names in runtime/launcher/texts.h.
PAGES = {
    "welcome": [], "main": [], "hover": ["point 1500 360", "wait 700"],
    "picture": ["choose PICTURE", "until settings", "point 900 420"], "sound": ["choose SOUND", "until settings"],
    "controls": ["choose CONTROLS", "until settings"], "system": ["choose TOOLS", "until tools", "choose SYSTEM", "until settings"],
    "saves": ["choose SAVES", "until saves"], "backups": ["choose SAVES", "until saves", "choose BACKUPS", "until pick"],
    "tools": ["choose TOOLS", "until tools"], "textures": ["choose TOOLS", "until tools", "choose TEXTURES_PAGE", "until textures"],
    "remaster": ["choose TOOLS", "until tools", "choose TEXTURES_PAGE", "until textures", "choose REMASTER", "until remaster"],
    "packs": ["choose TOOLS", "until tools", "choose TEXTURES_PAGE", "until textures", "choose MANAGE_PACKS", "until packs"],
    "keyboard": ["key Tab", "key Tab", "key Tab"], "update": ["choose INSTALL", "until update", "wait 900"],
}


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


def picture(program, github, language, name, saves, software):
    folder, first = OUT / f"{name}-{language}", "welcome" if name == "welcome" else "main"
    user, script, shot = folder / "user", folder / "script.txt", OUT / f"{name}-{language}.bmp"
    user.mkdir(parents=True)
    if first == "main":
        prepared_home(folder / "home", *[version for version in unpacked() if version != "france"])
        if saves:
            shutil.copytree(saves, user / "Saved games")
    (user / "settings.ini").write_text(f"launcher-language = {LANGUAGES[language]}\ndisc = 1\n", encoding="utf-8")
    script.write_text("\n".join([f"until {first}", "until looked", "wait 300", *PAGES[name], "wait 200",
                                 f"shot {shot.as_posix()}", "wait 300", "quit", ""]), encoding="utf-8")
    elsewhere = str(folder / "elsewhere")
    environment = {**os.environ, "FE_UPDATE_URL": github.url, "FE_HIDE_WINDOW": "1", "RECOMP_MUTE": "1",
                   "FE_LAUNCHER_SCRIPT": str(script), "LOCALAPPDATA": elsewhere, "XDG_DATA_HOME": elsewhere}
    if software or sys.platform not in ("win32", "darwin"):
        environment["SDL_RENDER_DRIVER"] = "software"
    if sys.platform not in ("win32", "darwin"):
        environment["SDL_VIDEO_DRIVER"] = "dummy"
    done = subprocess.run([program, "--user-dir", user, "--home", folder / "home"], env=environment, timeout=60,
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
    github = GitHub(offered(OUT))
    github.seconds = 6
    begin = time.monotonic()
    with ThreadPoolExecutor(4) as pool:
        jobs = [pool.submit(picture, program, github, language, page, args.saves, args.software)
                for page in args.pages or PAGES for language in args.language or sorted(LANGUAGES)]
        problems = [problem for job in jobs if (problem := job.result())]
    github.shutdown()
    print(f"{len(jobs) - len(problems)} pictures in {time.monotonic() - begin:.0f} s")
    return "\n".join(problems) or 0


if __name__ == "__main__":
    sys.exit(main())
