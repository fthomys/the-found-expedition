"""Pack the built program for players, as the CI does for the nightly and releases.

    python tools/package.py nightly-20261220-abc1234       build/release into dist/
    python tools/package.py v0.1.0 --preset release
    python tools/package.py test --clang DIR               with this clang instead of a download

Windows: a folder and a zip; the CI makes the installer from the folder with Inno
Setup (packaging/windows/installer.iss). Linux: a tar.gz, and an AppImage when
APPIMAGETOOL names appimagetool. macOS: an app, in a DMG and in a zip; needs the
Python package dmgbuild. The translator goes in as well (tools/translator.py),
nothing of the game does.
"""

import argparse
import os
import platform
import re
import shutil
import stat
import subprocess
import sys
import tarfile
from pathlib import Path

import translator

ROOT = Path(__file__).resolve().parent.parent
PACKAGING = ROOT / "packaging"
NAME = "the-found-expedition"
# How Linux knows the program: the desktop entry, its description and the window (runtime/main.c).
APP_ID = "io.github.fthomys.the_found_expedition"
# License texts that packages for other systems do not need.
ONLY_ON = {"OpenSSL.txt": ["linux", "macos"], "AppImage-runtime.txt": ["linux"], "MinGW-w64.txt": ["windows"]}
TITLE = "The Found Expedition"
SOURCE = "https://github.com/fthomys/the-found-expedition"
# How RecompLauncher sets the game up and starts it; it looks at the top of each package.
MANIFEST = "recomplauncher.json"
# The height Finder counts as part of a window, above the picture.
TITLE_BAR = 28


def system():
    return {"win32": "windows", "darwin": "macos"}.get(sys.platform, "linux")


def arch():
    machine = platform.machine().lower()
    return "arm64" if machine in ("arm64", "aarch64") else "x86_64"


def run(*command, **kwargs):
    subprocess.run([str(part) for part in command], check=True, **kwargs)


def filled(template, **values):
    text = (PACKAGING / template).read_text(encoding="utf-8")
    for key, value in values.items():
        text = text.replace(f"@{key}@", value)
    return text


def openssl_license():
    """OpenSSL is built into the programs on Linux and macOS (FE_STATIC_OPENSSL)."""
    candidates = []
    if shutil.which("brew"):
        prefix = subprocess.run(["brew", "--prefix", "openssl"], capture_output=True,
                                text=True).stdout.strip()
        candidates.append(Path(prefix) / "LICENSE.txt")
    candidates += [Path("/usr/share/doc/libssl-dev/copyright"), Path("/usr/share/doc/libssl3/copyright"),
                   Path("/usr/share/doc/libssl3t64/copyright"), Path("/usr/share/licenses/openssl/LICENSE.txt")]
    for path in candidates:
        if path.is_file():
            return path
    raise SystemExit("OpenSSL's license is not found; the package must carry it.")


def dependency(build, name):
    """Where CMake took a library's sources from: its download, or a folder it was given."""
    cache = build / "CMakeCache.txt"
    given = re.search(rf"^FETCHCONTENT_SOURCE_DIR_{name.upper()}:PATH=(.+)$",
                      cache.read_text(encoding="utf-8") if cache.is_file() else "", re.M)
    return Path(given[1]) if given else build / "_deps" / f"{name}-src"


def write_licenses(folder, build, parts):
    commit = subprocess.run(["git", "rev-parse", "HEAD"], cwd=ROOT, capture_output=True,
                            text=True).stdout.strip()
    folder.mkdir(parents=True)
    (folder / "licenses.txt").write_text(filled("licenses.txt", SOURCE=f"{SOURCE}/tree/{commit}"),
                                         encoding="utf-8")
    copies = {
        "the-found-expedition.txt": ROOT / "LICENSE",
        "CREDITS.md": ROOT / "CREDITS.md",
        "xboxrecomp.txt": ROOT / "xboxrecomp" / "LICENSE",
        "xboxrecomp-NOTICE.txt": ROOT / "xboxrecomp" / "NOTICE",
        "LGPL-2.1.txt": ROOT / "xboxrecomp" / "LICENSES" / "LGPL-2.1.txt",
        "SDL3.txt": dependency(build, "sdl3") / "LICENSE.txt",
        "glslang.txt": dependency(build, "glslang") / "LICENSE.txt",
        "SPIRV-Cross.txt": dependency(build, "spirv_cross") / "LICENSE",
        "capstone.txt": dependency(build, "capstone") / "LICENSE.TXT",
        "capstone-LLVM.txt": dependency(build, "capstone") / "LICENSE_LLVM.TXT",
        "Patrick-Hand.txt": ROOT / "third_party" / "fonts" / "hand-OFL.txt",
        "IM-Fell-English.txt": ROOT / "third_party" / "fonts" / "title-OFL.txt",
    }
    for name, path in translator.licenses(parts).items():
        if not path:
            raise SystemExit(f"No license found for {name}; the package must carry it.")
        copies[name] = path
    if system() != "windows":
        copies["OpenSSL.txt"] = openssl_license()
    if system() == "linux":
        copies["AppImage-runtime.txt"] = PACKAGING / "linux" / "appimage-runtime.txt"
    for name, source in copies.items():
        shutil.copyfile(source, folder / name)
    # Every text the list names has to be there, and the list has to name every text.
    listed = (folder / "licenses.txt").read_text(encoding="utf-8")
    named = {name for name in re.findall(r"[\w.-]+\.txt", listed) if system() in ONLY_ON.get(name, [system()])}
    there = {path.name for path in folder.glob("*.txt")} - {"licenses.txt"}
    if named != there:
        raise SystemExit(f"packaging/licenses.txt and the texts in the package differ: {sorted(named ^ there)}")


def built_program(build):
    path = build / "bin" / (NAME + (".exe" if system() == "windows" else ""))
    if not path.is_file():
        raise SystemExit(f"Not built: {path}. Run tools/build.py --program first.")
    return path


def stage(folder, build, version, clang):
    """The program, the translator, the README and the licenses in one folder."""
    folder.mkdir(parents=True)
    program = built_program(build)
    shutil.copy2(program, folder / program.name)
    (folder / "README.txt").write_text(filled("README.txt", VERSION=version), encoding="utf-8")
    # The launcher looks for updates where this is, on the channel it names.
    (folder / "version.txt").write_text(version + "\n", encoding="utf-8")
    shutil.copyfile(ROOT / MANIFEST, folder / MANIFEST)
    translator.build(folder / "translator", clang, translator.translator_program(build))
    write_licenses(folder / "licenses", build, folder / "translator")
    translator.check(folder / "translator", folder / program.name)


def pack_windows(dist, folder, base):
    shutil.make_archive(str(dist / base), "zip", folder.parent, folder.name)


def pack_linux(dist, folder, base, version):
    with tarfile.open(dist / f"{base}.tar.gz", "w:gz") as archive:
        archive.add(folder, arcname=folder.name)
    tool = os.environ.get("APPIMAGETOOL")
    if not tool:
        print("APPIMAGETOOL is not set: no AppImage")
        return
    appdir = dist / "AppDir"
    shutil.copytree(folder, appdir / "usr" / "bin", symlinks=True)
    (appdir / "usr" / "bin" / MANIFEST).rename(appdir / MANIFEST)
    run_script = appdir / "AppRun"
    run_script.write_text('#!/bin/sh\nhere="$(dirname "$(readlink -f "$0")")"\n'
                          f'exec "$here/usr/bin/{NAME}" "$@"\n', encoding="utf-8")
    run_script.chmod(run_script.stat().st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)
    for part, end in (("", "desktop"), ("usr/share/applications", "desktop"), ("usr/share/metainfo", "appdata.xml")):
        (appdir / part).mkdir(parents=True, exist_ok=True)
        shutil.copyfile(PACKAGING / "linux" / f"{APP_ID}.{end}", appdir / part / f"{APP_ID}.{end}")
    shutil.copyfile(ROOT / "assets" / "launcher-256.png", appdir / f"{NAME}.png")
    run(tool, appdir, dist / f"{base}.AppImage", env={**os.environ, "ARCH": arch()})
    shutil.rmtree(appdir)


def minimum_macos(program):
    """The oldest macOS the program was built for, from its load commands."""
    shown = subprocess.run(["vtool", "-show-build", program], capture_output=True, text=True).stdout
    found = re.search(r"minos\s+([0-9.]+)", shown)
    return found[1] if found else "11.0"


def pack_macos(dist, folder, base, version):
    app = dist / "app" / f"{TITLE}.app"
    contents = app / "Contents"
    (contents / "MacOS").mkdir(parents=True)
    resources = contents / "Resources"
    for item in folder.iterdir():
        if item.name == MANIFEST:
            shutil.copyfile(item, app.parent / MANIFEST)
            continue
        target = contents / "MacOS" if item.name.startswith(NAME) else resources
        target.mkdir(exist_ok=True)
        if item.is_dir():
            shutil.copytree(item, target / item.name, symlinks=True)
        else:
            shutil.copy2(item, target / item.name)
    resources.mkdir(exist_ok=True)
    shutil.copyfile(ROOT / "assets" / "launcher.icns", resources / "icon.icns")
    short = re.sub(r"[^0-9.]", "", version.split("-")[0].lstrip("v")) or "0.0.0"
    (contents / "Info.plist").write_text(
        filled("macos/Info.plist", VERSION=version, SHORT_VERSION=short, EXECUTABLE=NAME,
               MINIMUM=minimum_macos(contents / "MacOS" / NAME)), encoding="utf-8")
    run("codesign", "--force", "--deep", "--sign", "-", app)

    disk_image(dist / f"{base}.dmg", app)
    run("ditto", "-c", "-k", "--norsrc", "--noextattr", app.parent, dist / f"{base}.zip")
    shutil.rmtree(app.parent)


def disk_image(target, app):
    """The app and the Applications folder on the map that tools/package_art.py draws."""
    import dmgbuild

    size = sum(path.lstat().st_size for path in app.rglob("*"))
    dmgbuild.build_dmg(str(target), TITLE, settings={
        "files": [str(app)],
        "symlinks": {"Applications": "/Applications"},
        "icon": str(ROOT / "assets" / "launcher.icns"),
        # dmgbuild adds the @2x picture beside it for sharp displays.
        "background": str(ROOT / "assets" / "dmg-background.png"),
        "window_rect": ((200, 160), (720, 470 + TITLE_BAR)),
        "icon_locations": {app.name: (176, 226), "Applications": (548, 226)},
        "icon_size": 112,
        "text_size": 13,
        "format": "ULMO",
        # Its own reckoning can be too little for a package with a compiler in it.
        "size": str(size * 6 // 5 + (64 << 20)),
    })


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("version")
    parser.add_argument("--preset", default="release")
    parser.add_argument("--out", default=str(ROOT / "dist"))
    parser.add_argument("--clang", type=Path, help="for tools/translator.py")
    args = parser.parse_args()

    build = ROOT / "build" / args.preset
    dist = Path(args.out)
    base = f"{NAME}-{args.version}-{system()}-{arch()}"
    folder = dist / NAME
    shutil.rmtree(folder, ignore_errors=True)
    stage(folder, build, args.version, args.clang)
    if system() == "windows":
        pack_windows(dist, folder, base)
    elif system() == "linux":
        pack_linux(dist, folder, base, args.version)
        shutil.rmtree(folder)
    else:
        pack_macos(dist, folder, base, args.version)
        shutil.rmtree(folder)
    for path in sorted(dist.iterdir()):
        print(path)


if __name__ == "__main__":
    main()
