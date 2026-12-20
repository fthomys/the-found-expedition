"""Put what a player needs to prepare a disc into a folder: translator, Python and clang.

    python tools/translator.py FOLDER                             fetches Python and clang
    python tools/translator.py FOLDER --python DIR --clang DIR    takes ones that are there
    python tools/translator.py FOLDER --check PROGRAM             does it work with this program?

tools/package.py puts the folder into the packages as "translator", where the launcher
finds it. Nothing has to be installed then, not even git. The downloads are kept in
build/downloads and have to match the checksums below. Nothing of the game goes in, and
the check needs no game either: it compiles a library of a few lines.
"""

import argparse
import hashlib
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

from toolkit import PATCHES, STATE, prepare

ROOT = Path(__file__).resolve().parent.parent
DOWNLOADS = ROOT / "build" / "downloads"
CAPSTONE = "capstone==5.0.7"
SCRIPTS = ("prepare.py", "toolkit.py", "recompile.py", "arrange_code.py", "library.py", "progress.py")

PYTHON = "https://github.com/astral-sh/python-build-standalone/releases/download/20261215/cpython-3.13.18+20261215-"
CLANG = "https://github.com/mstorsjo/llvm-mingw/releases/download/20261215/llvm-mingw-20261215-ucrt-"
FETCHED = {
    ("windows", "x86_64"): (
        (PYTHON + "x86_64-pc-windows-msvc-install_only_stripped.tar.gz",
         "8eeb270d51cc9cd544cb6c314719f170b251859b61016ec7915494d016ef5932"),
        (CLANG + "x86_64.zip", "3a8a99a53ba23f48e8f9c41214e3170a97aeb1b0b7d9dd2eb4e2c514669a2797")),
    ("linux", "x86_64"): (
        (PYTHON + "x86_64-unknown-linux-gnu-install_only_stripped.tar.gz",
         "ff74eb4cbfedf13968cb04545b4626bbcd1c05bf976f7dbaa625cb5143ef44b7"),
        (CLANG + "ubuntu-22.04-x86_64.tar.xz", "7f4e94c4c3a22644d55d161c15c3c0cb4aae2373a83af87e460bb8c0af7058be")),
    ("linux", "arm64"): (
        (PYTHON + "aarch64-unknown-linux-gnu-install_only_stripped.tar.gz",
         "6ba18019c976442543df14609e3c8d32943a85dff417900cea3fc9290a61748d"),
        (CLANG + "ubuntu-22.04-aarch64.tar.xz", "8285046ceb5fb848bcdb8db2bdaef075725453b128ab339f8d4498140dd62eb5")),
    ("macos", "x86_64"): (
        (PYTHON + "x86_64-apple-darwin-install_only_stripped.tar.gz",
         "f42a1c210e73a27dcbecb5bafc0ef6733b5d9f2606c73fc714ecef3e3428cfc0"),
        (CLANG + "macos-universal.tar.xz", "b4351e7d29b9b0a706802a29e9006b0c617e06608d8d781d521d463c783bf46c")),
    ("macos", "arm64"): (
        (PYTHON + "aarch64-apple-darwin-install_only_stripped.tar.gz",
         "d48c41b0e03bb060c3a87e18b00e4b1947671fb0286fa6c9066e1637f40c82c8"),
        (CLANG + "macos-universal.tar.xz", "b4351e7d29b9b0a706802a29e9006b0c617e06608d8d781d521d463c783bf46c")),
}
# Parts of Python that only its developers and programs with windows need.
NOT_NEEDED = {"test", "tests", "idlelib", "tkinter", "turtledemo", "ensurepip", "lib2to3", "pip", "site-packages",
              "__pycache__", "pydoc_data"}

# Libraries beside clang that neither it nor the linker uses.
NOT_OF_CLANG = ("liblldb", "libclang.", "libLTO", "libRemarks", "libomp")
# A library as tools/recompile.py makes one, with the mathematics and a register in it.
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


def python_in(folder):
    return folder / "python.exe" if sys.platform == "win32" else folder / "bin" / "python3"


def copy_python(source, target):
    """Python with its library, without what the translator never uses, and capstone."""
    if sys.platform == "win32":
        shutil.copytree(source / "Lib", target / "Lib", ignore=lambda _, names: NOT_NEEDED & set(names))
        shutil.copytree(source / "DLLs", target / "DLLs", ignore=shutil.ignore_patterns("_test*", "tcl*", "tk*", "*.ico"))
        for name in ("python.exe", "LICENSE.txt", *(path.name for path in source.glob("*.dll"))):
            shutil.copy2(source / name, target / name)
        packages = target / "Lib" / "site-packages"
    else:
        library = next((source / "lib").glob("python3.*"))
        shutil.copytree(library, target / "lib" / library.name, symlinks=True,
                        ignore=lambda _, names: NOT_NEEDED & set(names) | {n for n in names if n.startswith("config-")})
        for path in (source / "lib").glob("libpython*"):
            shutil.copy2(path, target / "lib" / path.name, follow_symlinks=False)
        (target / "bin").mkdir()
        shutil.copy2(source / "bin" / "python3", target / "bin" / "python3")
        packages = target / "lib" / library.name / "site-packages"
    subprocess.run([sys.executable, "-m", "pip", "install", "--quiet", "--no-deps", "--only-binary", ":all:",
                    "--no-compile", "--target", packages, CAPSTONE], check=True)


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


def build(folder, python=None, clang=None):
    """Make the folder, which must not be there yet."""
    if not (python and clang):
        if system() not in FETCHED:
            raise SystemExit(f"No Python and clang are known for {' '.join(system())}.")
        python, clang = (fetch(*source) for source in FETCHED[system()])
    toolkit = prepare()
    folder.mkdir(parents=True)
    quiet = shutil.ignore_patterns("__pycache__", "test_*.py", "tests")
    shutil.copytree(toolkit / "tools", folder / "build" / "toolkit" / "tools", ignore=quiet)
    shutil.copytree(toolkit / "templates" / "runtime", folder / "build" / "toolkit" / "templates" / "runtime")
    shutil.copytree(toolkit / "src" / "kernel", folder / "build" / "toolkit" / "src" / "kernel",
                    ignore=lambda where, names: [n for n in names if not n.endswith(".h")])
    shutil.copy2(toolkit / STATE, folder / "build" / "toolkit" / STATE)
    shutil.copytree(PATCHES, folder / "patches" / "xboxrecomp")
    shutil.copytree(ROOT / "config", folder / "config")
    shutil.copytree(ROOT / "runtime" / "library", folder / "runtime" / "library")
    for path in [ROOT / "runtime" / "game_library.h", *(ROOT / "runtime").glob("manual_*.c")]:
        shutil.copy2(path, folder / "runtime" / path.name)
    (folder / "tools").mkdir()
    for name in SCRIPTS:
        shutil.copy2(ROOT / "tools" / name, folder / "tools" / name)
    (folder / "python").mkdir()
    copy_python(Path(python), folder / "python")
    copy_clang(Path(clang), folder / "clang")
    # The player's copy may not be writable, so what Python would keep there is made now.
    subprocess.run([python_in(folder / "python"), "-s", "-m", "compileall", "-q", "--invalidation-mode",
                    "unchecked-hash", folder / "python", folder / "tools", folder / "build"], check=True)


def check(folder, program):
    """Use what is in the folder as the launcher does, as far as that goes without a game."""
    python = [python_in(folder / "python"), "-X", "utf8", "-B", "-s"]
    for module in ("xiso", "xbe_parser", "disasm", "func_id", "abi_analysis", "recomp"):
        subprocess.run([*python, "-m", f"tools.{module}", "--help"], cwd=folder / "build" / "toolkit", check=True,
                       stdout=subprocess.DEVNULL)
    with tempfile.TemporaryDirectory(prefix="Prüfung ") as home:
        source = Path(home) / "gen" / "check" / "src"
        source.mkdir(parents=True)
        for name, text in CHECK.items():
            (source / name).write_text(text, encoding="utf-8")
        subprocess.run([*python, folder / "tools" / "library.py", "check"], check=True,
                       env={**os.environ, "FE_HOME": home, "FE_CLANG": ""})
        library = next(path for path in source.parent.glob("game.*") if path.suffix in (".dll", ".so", ".dylib"))
        done = subprocess.run([program, "--test-library", library], capture_output=True, text=True)
        print(done.stdout + done.stderr, end="")
        if done.returncode:
            raise SystemExit(f"{program} cannot use what the translator made ({done.returncode}).")


def licenses(folder):
    """{name: file} of what came from elsewhere."""
    python = folder / "python"
    found = {
        "Python.txt": next(iter([*python.glob("LICENSE.txt"), *python.glob("lib/python3.*/LICENSE.txt")]), None),
        "capstone.txt": next(iter([*python.glob("**/capstone-*/**/LICENSE*"), *python.glob("**/capstone/LICENSE*")]), None),
        "LLVM.txt": next(iter((folder / "clang").glob("LICENSE*")), None),
    }
    return found


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("folder", type=Path)
    parser.add_argument("--python", type=Path, help="folder of a Python")
    parser.add_argument("--clang", type=Path, help="folder of a clang, the one with bin in it")
    parser.add_argument("--check", type=Path, metavar="PROGRAM")
    args = parser.parse_args()
    if args.check:
        check(args.folder.resolve(), args.check.resolve())
        return
    if bool(args.python) != bool(args.clang):
        parser.error("name both --python and --clang, or neither")
    build(args.folder.resolve(), args.python, args.clang)
    for name, path in licenses(args.folder).items():
        print(f"{name}: {path or 'not found'}")
    size = sum(path.stat().st_size for path in args.folder.rglob("*") if path.is_file())
    print(f"{args.folder}: {size >> 20} MB")


if __name__ == "__main__":
    main()
