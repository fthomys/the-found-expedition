"""Pack the built programs for players, as the CI does for the nightly and releases.

    python tools/package.py nightly-20261220-abc1234       build/release into dist/
    python tools/package.py v0.1.0 --preset release

Windows: a folder and a zip; the CI makes the installer from the folder with Inno
Setup (packaging/windows/installer.iss). Linux: a tar.gz, and an AppImage when
APPIMAGETOOL names appimagetool. macOS: an app, in a DMG and in a zip.

Nothing of the game goes in: the CI builds without a disc, and those programs only
say so until the launcher translates the player's disc on their computer.
"""

import argparse
import os
import platform
import re
import shutil
import stat
import struct
import subprocess
import sys
import tarfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PACKAGING = ROOT / "packaging"
NAME = "the-found-expedition"
TITLE = "The Found Expedition"
VERSIONS = ["germany", "europe", "usa"]
# What a package starts until the launcher exists; without a game they all say the same.
ENTRY = f"{NAME}-usa"
SOURCE = "https://github.com/fthomys/the-found-expedition"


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
                   Path("/usr/share/licenses/openssl/LICENSE.txt")]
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


def write_licenses(folder, build):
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
        "SDL3.txt": dependency(build, "sdl3") / "LICENSE.txt",
        "glslang.txt": dependency(build, "glslang") / "LICENSE.txt",
        "SPIRV-Cross.txt": dependency(build, "spirv_cross") / "LICENSE",
    }
    if system() != "windows":
        copies["OpenSSL.txt"] = openssl_license()
    for name, source in copies.items():
        shutil.copyfile(source, folder / name)


def programs(build):
    suffix = ".exe" if system() == "windows" else ""
    found = [build / "bin" / f"{NAME}-{version}{suffix}" for version in VERSIONS]
    missing = [path for path in found if not path.is_file()]
    if missing:
        raise SystemExit(f"Not built: {', '.join(map(str, missing))}. Run tools/build.py first.")
    return found


def stage(folder, build, version):
    """The programs, the README and the licenses in one folder."""
    folder.mkdir(parents=True)
    for program in programs(build):
        shutil.copy2(program, folder / program.name)
    (folder / "README.txt").write_text(filled("README.txt", VERSION=version), encoding="utf-8")
    write_licenses(folder / "licenses", build)


def placeholder_icon(path, size=256):
    """A plain square until the project has its logo (docs/development.md)."""
    pixel = bytes((0xC9, 0xB8, 0x8E, 0xFF))
    rows = b"".join(b"\0" + pixel * size for _ in range(size))

    def chunk(kind, data):
        return (struct.pack(">I", len(data)) + kind + data
                + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF))

    header = struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0)
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header)
                     + chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b""))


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
    shutil.copytree(folder, appdir / "usr" / "bin")
    run_script = appdir / "AppRun"
    run_script.write_text('#!/bin/sh\nhere="$(dirname "$(readlink -f "$0")")"\n'
                          f'exec "$here/usr/bin/{ENTRY}" "$@"\n', encoding="utf-8")
    run_script.chmod(run_script.stat().st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)
    shutil.copyfile(PACKAGING / "linux" / f"{NAME}.desktop", appdir / f"{NAME}.desktop")
    placeholder_icon(appdir / f"{NAME}.png")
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
        target = contents / "MacOS" if item.name.startswith(NAME) else resources
        target.mkdir(exist_ok=True)
        (shutil.copytree if item.is_dir() else shutil.copy2)(item, target / item.name)
    short = re.sub(r"[^0-9.]", "", version.split("-")[0].lstrip("v")) or "0.0.0"
    (contents / "Info.plist").write_text(
        filled("macos/Info.plist", VERSION=version, SHORT_VERSION=short, EXECUTABLE=ENTRY,
               MINIMUM=minimum_macos(contents / "MacOS" / ENTRY)), encoding="utf-8")
    run("codesign", "--force", "--deep", "--sign", "-", app)

    image = dist / "dmg"
    image.mkdir()
    shutil.copytree(app, image / app.name, symlinks=True)
    (image / "Applications").symlink_to("/Applications")
    shutil.copy2(folder / "README.txt", image / "README.txt")
    run("hdiutil", "create", "-volname", TITLE, "-srcfolder", image, "-format", "UDZO", "-ov",
        dist / f"{base}.dmg")
    run("ditto", "-c", "-k", "--norsrc", "--noextattr", "--keepParent", app, dist / f"{base}.zip")
    shutil.rmtree(image)
    shutil.rmtree(app.parent)


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("version")
    parser.add_argument("--preset", default="release")
    parser.add_argument("--out", default=str(ROOT / "dist"))
    args = parser.parse_args()

    build = ROOT / "build" / args.preset
    dist = Path(args.out)
    base = f"{NAME}-{args.version}-{system()}-{arch()}"
    folder = dist / NAME
    shutil.rmtree(folder, ignore_errors=True)
    stage(folder, build, args.version)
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
