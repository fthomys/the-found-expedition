"""Compile the translated code of a disc into its game library.

    python tools/library.py usa             gen/usa/game.dll, .so or .dylib
    python tools/library.py usa -j 6 -O2    fewer compilers at once, another optimisation

Needs clang and lld and nothing else, no C library and no headers of the system:
runtime/library/ has what the code uses, and the program supplies the rest when it
loads the library (runtime/game_library.h). Only files that changed are compiled.
FE_CLANG names the folder of a clang to use.
"""

import argparse
import concurrent.futures
import functools
import hashlib
import json
import os
import platform
import shutil
import subprocess
import sys
import time
from pathlib import Path

from toolkit import HOME, prepare

ROOT = Path(__file__).resolve().parent.parent
GEN = HOME / "gen"
OURS = ROOT / "runtime" / "library"
SUFFIX = {"win32": ".dll", "darwin": ".dylib"}.get(sys.platform, ".so")
JOBS = max(1, (os.cpu_count() or 4) * 3 // 4)
FLAGS = ["-w", "-ffreestanding", "-nostdlibinc", "-fno-strict-aliasing", "-ffp-contract=off",
         "-fno-math-errno", "-fno-stack-protector", "-fvisibility=hidden",
         # Without these tables a crash report cannot follow the calls.
         "-fasynchronous-unwind-tables"]
ARM = platform.machine().lower() in ("arm64", "aarch64")
# Named always: the clang in a package compiles for Windows unless it is told.
TARGET = "--target=" + {"win32": "x86_64-w64-windows-gnu",
                        "darwin": f"{'arm64' if ARM else 'x86_64'}-apple-macos11.0"}.get(
                            sys.platform, f"{'aarch64' if ARM else 'x86_64'}-linux-gnu")
FLAGS.append(TARGET)
if sys.platform != "win32":
    FLAGS.append("-fPIC")


def library_path(version):
    return GEN / version / f"game{SUFFIX}"


@functools.cache
def find_clang():
    suffix = ".exe" if sys.platform == "win32" else ""
    if os.environ.get("FE_CLANG"):
        return Path(os.environ["FE_CLANG"]) / f"clang{suffix}"
    if (bundled := ROOT / "clang" / "bin" / f"clang{suffix}").exists():
        return bundled
    if found := shutil.which("clang"):
        return Path(found)
    if sys.platform == "win32":
        installer = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio" / "Installer"
        found = subprocess.run(
            [installer / "vswhere.exe", "-latest", "-products", "*", "-find",
             r"VC\Tools\Llvm\x64\bin\clang.exe"], capture_output=True, text=True).stdout.splitlines()
        if found:
            return Path(found[0])
        raise SystemExit('No clang found. Add "C++ Clang tools for Windows" in the Visual Studio '
                         "installer, or name the folder of another clang in FE_CLANG.")
    raise SystemExit("No clang found. Install clang and lld, or name the folder of clang in FE_CLANG.")


def run(command):
    quiet = {"creationflags": subprocess.CREATE_NO_WINDOW} if sys.platform == "win32" else {}
    done = subprocess.run([str(part) for part in command], capture_output=True, text=True,
                          errors="replace", **quiet)
    if done.returncode:
        raise RuntimeError(f"{' '.join(map(str, command))}\n{done.stdout}{done.stderr}")


def mac_link_commands(clang, system, objects, target):
    """Without Xcode, which a player does not have: with lld, and against a stand-in for the program."""
    program = objects.with_name("program")
    lld = [clang, system, "-nostdlib", "-fuse-ld=lld"]
    return [[*lld, "-ffreestanding", "-Wl,-undefined,dynamic_lookup", OURS / "program.c", "-o", program],
            [*lld, "-bundle", f"-Wl,-bundle_loader,{program}", f"@{objects}", "-o", target]]


def link_command(clang, objects, target):
    command = [clang, TARGET, "-shared", "-nostdlib", f"@{objects}", "-o", target]
    if sys.platform == "win32":
        # The .pdb gives a crash report the names of the game's functions.
        return command + ["-fuse-ld=lld", "-Wl,--entry,DllMainCRTStartup", f"-Wl,--pdb={target.with_suffix('.pdb')}"]
    if sys.platform == "darwin":
        return command + ["-Wl,-undefined,dynamic_lookup", "-lSystem"]
    return command + ["-fuse-ld=lld"]


def build(version, jobs=JOBS, optimisation="-O1", report=lambda done, total: None):
    """Bring the library up to date; returns how many files were compiled."""
    source, objects = GEN / version / "src", GEN / version / "objects"
    target, toolkit, clang = library_path(version), prepare(), find_clang()
    includes = [source, OURS / "include", toolkit / "templates" / "runtime",
                toolkit / "src" / "kernel", ROOT / "runtime"]
    flags = [*FLAGS, optimisation, *(f"-I{folder}" for folder in includes)]

    compiler = subprocess.run([clang, "--version"], capture_output=True, text=True).stdout
    # Without the folders, which can be others at each start of an AppImage.
    shared = hashlib.sha256((compiler.splitlines()[0] + " ".join([*FLAGS, optimisation])).encode())
    for path in [*sorted(OURS.rglob("*.h")), ROOT / "runtime" / "game_library.h",
                 toolkit / "templates" / "runtime" / "recomp_types.h",
                 toolkit / "src" / "kernel" / "recomp_regs.h", *sorted(source.glob("*.h"))]:
        shared.update(path.read_bytes())

    stamp = objects / "state.json"
    objects.mkdir(parents=True, exist_ok=True)
    before = json.loads(stamp.read_text(encoding="utf-8")) if stamp.exists() else {}
    files = [OURS / "library.c", *sorted(source.glob("*.c"))]
    keys = {path.name: hashlib.sha256(shared.digest() + path.read_bytes()).hexdigest() for path in files}
    # The largest first, so that no long one is left over at the end.
    todo = sorted((path for path in files if before.get(path.name) != keys[path.name]
                   or not (objects / f"{path.stem}.o").exists()),
                  key=lambda path: -path.stat().st_size)
    if not todo and target.exists() and set(before) == set(keys):
        return 0

    def compile_one(path):
        prelude = [] if path.name in ("library.c", "library_hooks.c") else ["-include", OURS / "library.h"]
        run([clang, *flags, *prelude, "-c", path, "-o", objects / f"{path.stem}.o"])
        return path.name

    state = {name: key for name, key in before.items() if keys.get(name) == key}
    pool = concurrent.futures.ThreadPoolExecutor(jobs)
    try:
        for done, job in enumerate(concurrent.futures.as_completed(
                [pool.submit(compile_one, path) for path in todo]), 1):
            name = job.result()
            state[name] = keys[name]
            report(done, len(todo))
    finally:
        # Also after an error or Ctrl+C: what is finished stays finished.
        pool.shutdown(cancel_futures=True)
        stamp.write_text(json.dumps(state, indent=1), encoding="utf-8")

    names = objects / "files.txt"
    names.write_text("\n".join(f'"{(objects / path.stem).as_posix()}.o"' for path in files), encoding="utf-8")
    new = target.with_name(f"new-{target.name}")
    bundled = clang.parent == ROOT / "clang" / "bin"
    for command in (mac_link_commands(clang, TARGET, names, new) if bundled and sys.platform == "darwin"
                    else [link_command(clang, names, new)]):
        run(command)
    os.replace(new, target)
    if new.with_suffix(".pdb").exists():
        os.replace(new.with_suffix(".pdb"), target.with_suffix(".pdb"))
    new.with_suffix(".lib").unlink(missing_ok=True)
    return len(todo)


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("versions", nargs="+")
    parser.add_argument("-j", "--jobs", type=int, default=JOBS)
    parser.add_argument("-O", dest="level", default="1", help="1 unless said otherwise")
    args = parser.parse_args()
    for version in args.versions:
        start = time.monotonic()

        def report(done, total):
            if sys.stdout.isatty() or done == total:
                print(f"\r{version}: compiled {done} of {total}", end="", flush=True)

        try:
            count = build(version, args.jobs, f"-O{args.level}", report)
        except RuntimeError as error:
            raise SystemExit(f"\n{error}")
        print(f"{chr(10) if count else ''}{library_path(version).relative_to(HOME)}: "
              f"{count} files in {time.monotonic() - start:.0f} s")


if __name__ == "__main__":
    main()
