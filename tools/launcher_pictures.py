"""Pictures of the launcher with a newer version on offer: its first page, its main page and Tools.

    python tools/launcher_pictures.py                both languages, into build/launcher-pictures/
    python tools/launcher_pictures.py --language de  only German

A server on this computer stands in for GitHub (FE_UPDATE_URL), as in tools/update_test.py,
and the launcher runs as a package with a window nobody sees. For the main page the
discs in orig/ are linked into a scratch home, never copied; the player's folders are not touched.
"""

import argparse
import os
import platform
import shutil
import subprocess
import sys

from run import ROOT, read_bmp, unpacked, write_png
from update_test import NAME, OLD, GitHub

OUT = ROOT / "build" / "launcher-pictures"
LANGUAGES = {"en": 1, "de": 2}
LIBRARY = {"win32": "game.dll", "darwin": "game.dylib"}.get(sys.platform, "game.so")


def offered(folder):
    """A file named as the package of this system is, which the launcher never fetches here."""
    machine = "arm64" if platform.machine().lower() in ("arm64", "aarch64") else "x86_64"
    system = {"win32": f"windows-{machine}-setup.exe", "darwin": f"macos-{machine}.dmg"}
    path = folder / f"{NAME}-new-{system.get(sys.platform, f'linux-{machine}.tar.gz')}"
    path.write_bytes(b"not fetched")
    return path


def prepared_home(home):
    """A home in which the launcher finds every disc ready, made of links to the real files."""
    for version in unpacked():
        for part, name in (("gen", LIBRARY), ("orig", "default.xbe")):
            source = ROOT / part / version / name
            if not source.exists():
                sys.exit(f"{source} is missing: prepare {version} first")
            (home / part / version).mkdir(parents=True)
            os.link(source, home / part / version / name)


def picture(program, github, folder, language, page, name=None, steps=""):
    """`steps` are lines of the launcher's script after `page` came, such as a click."""
    user, script = folder / "user", folder / "script.txt"
    user.mkdir(parents=True, exist_ok=True)
    (user / "settings.ini").write_text(f"launcher-language = {LANGUAGES[language]}\n", encoding="utf-8")
    shot = OUT / f"{name or page}-{language}.bmp"
    script.write_text(f"until {page}\nuntil looked\nwait 300\n{steps}shot {shot.as_posix()}\nwait 300\nquit\n",
                      encoding="utf-8")
    elsewhere = str(folder / "elsewhere")
    environment = {**os.environ, "FE_UPDATE_URL": github.url, "FE_HIDE_WINDOW": "1", "RECOMP_MUTE": "1",
                   "FE_LAUNCHER_SCRIPT": str(script), "LOCALAPPDATA": elsewhere, "XDG_DATA_HOME": elsewhere}
    if sys.platform not in ("win32", "darwin"):
        environment |= {"SDL_VIDEO_DRIVER": "dummy", "SDL_RENDER_DRIVER": "software"}
    subprocess.run([program, "--user-dir", user, "--home", folder / "home"], env=environment, timeout=90,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    if not shot.exists():
        sys.exit(f"no picture of {page} in {language}: see {user}")
    write_png(shot.with_suffix(".png"), *read_bmp(shot))
    shot.unlink()
    print(shot.with_suffix(".png"))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--language", choices=sorted(LANGUAGES), action="append")
    args = parser.parse_args()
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
    for language in args.language or sorted(LANGUAGES):
        picture(program, github, OUT / f"welcome-{language}", language, "welcome")
        folder = OUT / f"main-{language}"
        prepared_home(folder / "home")
        picture(program, github, folder, language, "main")
        # "Tools", the first entry under Play.
        picture(program, github, folder, language, "main", "tools", "click 546 392\nwait 300\n")
    github.shutdown()


if __name__ == "__main__":
    main()
