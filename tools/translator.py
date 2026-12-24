"""Put what a player needs to prepare a disc into a folder: recomp and clang.

    python tools/translator.py FOLDER                     fetches clang
    python tools/translator.py FOLDER --clang DIR         takes one that is there
    python tools/translator.py FOLDER --check PROGRAM     does it work with this program?

tools/package.py puts the folder into the packages as "translator", where the launcher
finds it. Nothing has to be installed then. The download is kept in build/downloads and
has to match the checksum below. Nothing of the game goes in, and the check needs no
game either: it compiles a library of a few lines.
"""

import argparse
import hashlib
import json
import os
import platform
import shutil
import subprocess
import sys
import tarfile
import tempfile
import urllib.request
import zipfile
from pathlib import Path

from toolkit import prepare, translator_program

ROOT = Path(__file__).resolve().parent.parent
DOWNLOADS = ROOT / "build" / "downloads"

CLANG = "https://github.com/mstorsjo/llvm-mingw/releases/download/20261215/llvm-mingw-20261215-ucrt-"
FETCHED = {
    ("windows", "x86_64"): (CLANG + "x86_64.zip", "3a8a99a53ba23f48e8f9c41214e3170a97aeb1b0b7d9dd2eb4e2c514669a2797"),
    ("linux", "x86_64"): (CLANG + "ubuntu-22.04-x86_64.tar.xz",
                          "7f4e94c4c3a22644d55d161c15c3c0cb4aae2373a83af87e460bb8c0af7058be"),
    ("linux", "arm64"): (CLANG + "ubuntu-22.04-aarch64.tar.xz",
                         "8285046ceb5fb848bcdb8db2bdaef075725453b128ab339f8d4498140dd62eb5"),
    ("macos", "arm64"): (CLANG + "macos-universal.tar.xz", "b4351e7d29b9b0a706802a29e9006b0c617e06608d8d781d521d463c783bf46c"),
}

# Libraries beside clang that neither it nor the linker uses.
# Python and libffi are the debugger's, and no program here loads the last two.
NOT_OF_CLANG = ("liblldb", "libclang.", "libLTO", "libRemarks", "libomp", "libpython", "libffi", "libclang_rt.",
                "libwinpthread")
# push ebp; mov ebp, esp; pop ebp; ret, for recomp: a program with nothing else in it.
SMALL_CODE = bytes.fromhex("558bec5dc3")
SMALL_PROGRAM = {
    "base_address": "0x00010000", "image_size": 0x2000, "entry_point": "0x00011000", "kernel_imports": [],
    "sections": [{"name": ".text", "virtual_addr": "0x00011000", "virtual_size": len(SMALL_CODE),
                  "raw_addr": "0x00001000", "raw_size": len(SMALL_CODE), "executable": True}]}
# A library as recomp prepare makes one, with the mathematics and a register in it.
CHECK = {
    "library_info.h": '#define LIBRARY_XBE_SHA256 "check"\n',
    "library_hooks.c": '#include "game_library.h"\n\nconst GameLibraryHook library_hooks[] = { { 0 } };\n',
    "code_00010000.c": '''#include "recomp_types.h"
#include <math.h>

int recomp_dispatch_init(void) { return 1; }
recomp_func_t recomp_lookup(uint32_t va) { return 0; }
void xbe_entry_point(void) { g_eax += (uint32_t)floor(g_eax + 2.5); }
'''}


def system():
    name = {"win32": "windows", "darwin": "macos"}.get(sys.platform, "linux")
    return name, "arm64" if platform.machine().lower() in ("arm64", "aarch64") else "x86_64"


def fetch(url, checksum):
    """Download and unpack an archive; returns the one folder in it."""
    DOWNLOADS.mkdir(parents=True, exist_ok=True)
    archive = DOWNLOADS / url.rsplit("/", 1)[1]
    if not archive.exists():
        draft = archive.with_name(archive.name + ".part")
        with urllib.request.urlopen(url) as source, open(draft, "wb") as target:
            shutil.copyfileobj(source, target)
        draft.rename(archive)
    if hashlib.sha256(archive.read_bytes()).hexdigest() != checksum:
        raise SystemExit(f"{archive} is not the file that was expected. Delete it and try again.")
    folder = DOWNLOADS / checksum[:16]
    if not folder.exists():
        draft = folder.with_name(folder.name + ".part")
        shutil.rmtree(draft, ignore_errors=True)
        if archive.suffix == ".zip":
            with zipfile.ZipFile(archive) as packed:
                packed.extractall(draft)
        else:
            with tarfile.open(archive) as packed:
                packed.extractall(draft, filter="tar")
        draft.rename(folder)
    return next(path for path in folder.iterdir() if path.is_dir())


def copy_clang(source, target):
    """The compiler and the linker, the libraries they are made of, and clang's own headers."""
    end = ".exe" if sys.platform == "win32" else ""
    linkers = ["lld", "ld.lld", "ld64.lld"]
    (target / "bin").mkdir(parents=True)
    for path in (source / "bin").iterdir():
        stem = path.name.removesuffix(end)
        library = path.suffix == ".dll" and not path.name.startswith(NOT_OF_CLANG)
        if stem in ("clang", *linkers) or stem.removeprefix("clang-").isdigit() or library:
            shutil.copy2(path, target / "bin" / path.name, follow_symlinks=False)
    # One program under several names. The one clang asks for on a Mac is left out of llvm-mingw.
    if sys.platform == "darwin" and not (target / "bin" / "ld64.lld").exists():
        (target / "bin" / "ld64.lld").symlink_to("ld.lld")
    for pattern in ("*.so*", "*.dylib"):
        for path in (source / "lib").glob(pattern):
            if path.name.startswith(NOT_OF_CLANG):
                continue
            (target / "lib").mkdir(exist_ok=True)
            shutil.copy2(path, target / "lib" / path.name, follow_symlinks=False)
    for headers in (source / "lib" / "clang").glob("*/include"):
        shutil.copytree(headers, target / "lib" / "clang" / headers.parent.name / "include")
    for path in source.glob("LICENSE*"):
        shutil.copy2(path, target / "LICENSE.txt")
    # On Windows a part of its runtime is in each of these programs.
    for path in source.glob("x86_64-w64-mingw32/share/mingw32/COPYING.MinGW-w64-runtime.txt"):
        shutil.copy2(path, target / "MinGW-w64.txt")


def copy_sources(folder):
    """What recomp reads: addresses, hooks and the headers a game library is compiled with."""
    toolkit = prepare()
    shutil.copytree(toolkit / "templates" / "runtime", folder / "build" / "toolkit" / "templates" / "runtime")
    shutil.copytree(toolkit / "src" / "kernel", folder / "build" / "toolkit" / "src" / "kernel",
                    ignore=lambda where, names: [n for n in names if not n.endswith(".h")])
    shutil.copytree(ROOT / "config", folder / "config")
    shutil.copytree(ROOT / "runtime" / "library", folder / "runtime" / "library")
    for path in [ROOT / "runtime" / "game_library.h", *(ROOT / "runtime").glob("manual_*.c")]:
        shutil.copy2(path, folder / "runtime" / path.name)


def build(folder, clang=None, recomp=None):
    """Make the folder, which must not be there yet."""
    if not (recomp := recomp or translator_program()):
        raise SystemExit("recomp is not built: python tools/build.py --program")
    if not clang:
        if system() not in FETCHED:
            raise SystemExit(f"No clang is known for {' '.join(system())}.")
        clang = fetch(*FETCHED[system()])
    folder.mkdir(parents=True)
    copy_sources(folder)
    (folder / "bin").mkdir()
    shutil.copy2(recomp, folder / "bin" / recomp.name)
    copy_clang(Path(clang), folder / "clang")


def check_recomp(recomp, home):
    (home / "small.xbe").write_bytes(b"XBEH".ljust(0x1000, b"\0") + SMALL_CODE)
    (home / "small.json").write_text(json.dumps(SMALL_PROGRAM), encoding="utf-8")
    subprocess.run([recomp, "disasm", home / "small.xbe", "--analysis-json", home / "small.json", "-o", home],
                   check=True, stdout=subprocess.DEVNULL)
    found = [(f["start"], f["end"]) for f in json.loads((home / "functions.json").read_text(encoding="utf-8"))]
    if found != [("0x00011000", "0x00011005")]:
        raise SystemExit(f"{recomp} finds {found} in a program with one function.")
    subprocess.run([recomp, "lift", home / "small.xbe", "--analysis-json", home / "small.json",
                    "--functions", home / "functions.json", "--gen-dir", home, "--game-name", "check"],
                   check=True, stdout=subprocess.DEVNULL)
    if "POP32(esp, ebp);" not in (home / "recomp_0000.c").read_text(encoding="utf-8"):
        raise SystemExit(f"{recomp} does not translate a program with one function.")
    print("recomp finds the function and translates it")


def check(folder, program):
    """Use what is in the folder as the launcher does, as far as that goes without a game."""
    recomp = next((folder / "bin").iterdir())
    with tempfile.TemporaryDirectory(prefix="Prüfung ") as home:
        check_recomp(recomp, Path(home))
        source = Path(home) / "gen" / "check" / "src"
        source.mkdir(parents=True)
        for name, text in CHECK.items():
            (source / name).write_text(text, encoding="utf-8")
        subprocess.run([recomp, "compile", "check", "--home", home], check=True,
                       env={**os.environ, "FE_CLANG": ""})
        library = next(path for path in source.parent.glob("game.*") if path.suffix in (".dll", ".so", ".dylib"))
        done = subprocess.run([program, "--test-library", library], capture_output=True, text=True)
        print(done.stdout + done.stderr, end="")
        if done.returncode:
            raise SystemExit(f"{program} cannot use what the translator made ({done.returncode}).")


def licenses(folder):
    """{name: file} of what came from elsewhere."""
    found = {"LLVM.txt": next(iter((folder / "clang").glob("LICENSE*")), None)}
    if sys.platform == "win32":
        found["MinGW-w64.txt"] = next(iter((folder / "clang").glob("MinGW*")), None)
    return found


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("folder", type=Path)
    parser.add_argument("--clang", type=Path, help="folder of a clang, the one with bin in it")
    parser.add_argument("--check", type=Path, metavar="PROGRAM")
    args = parser.parse_args()
    if args.check:
        check(args.folder.resolve(), args.check.resolve())
        return
    build(args.folder.resolve(), args.clang)
    for name, path in licenses(args.folder).items():
        print(f"{name}: {path or 'not found'}")
    size = sum(path.stat().st_size for path in args.folder.rglob("*") if path.is_file())
    print(f"{args.folder}: {size >> 20} MB")


if __name__ == "__main__":
    main()
