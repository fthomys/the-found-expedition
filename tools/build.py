"""Build the program, and the game library of each translated disc.

    python tools/build.py                  with every version in gen/
    python tools/build.py germany          with one version
    python tools/build.py --preset abi-check germany
    python tools/build.py --program        only the program, which holds no game
    python tools/build.py -j 6             fewer compilers at once
    python tools/build.py -D FE_STATIC_OPENSSL=ON      a CMake setting, as the packages use
    python tools/build.py --fresh          CMake looks at the compiler anew and shows each of its checks
    python tools/build.py --verbose        every call of the compiler

On Windows this sets up the Visual Studio compiler itself, so it works from
any shell. The program ends up in build/<preset>/bin/, a library in gen/<version>/. Then
the tests that need no disc run, and each library says what it was made from.
"""

import argparse
import json
import os
import platform
import shutil
import subprocess
import sys
from pathlib import Path

from toolkit import HOME, translator_program

ROOT = Path(__file__).resolve().parent.parent


def visual_studio_environment():
    """The environment vcvars64.bat leaves behind, with CMake's Ninja on the path."""
    installer = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio" / "Installer"
    found = subprocess.run(
        [installer / "vswhere.exe", "-latest", "-products", "*", "-property", "installationPath",
         "-requires", "Microsoft.VisualStudio.Component.VC.Tools.x86.x64"],
        capture_output=True, text=True).stdout.strip()
    if not found:
        raise SystemExit("No Visual Studio with the C++ desktop workload found.")
    script = Path(found) / "VC" / "Auxiliary" / "Build" / "vcvars64.bat"
    dump = subprocess.run(f'cmd /s /c ""{script}" >nul 2>&1 && set"',
                          capture_output=True, text=True, errors="replace").stdout
    return dict(line.split("=", 1) for line in dump.splitlines() if "=" in line[1:])


def machine():
    name = platform.machine().lower()
    return {"amd64": "x86-64", "x86_64": "x86-64", "arm64": "ARM64", "aarch64": "ARM64"}.get(name, name)


def emitted(version):
    """From the disc's machine code to C to this computer's: the numbers of the last translation."""
    folder = HOME / "gen" / version
    summary = folder / "analysis" / "disasm" / "summary.json"
    library = next((path for path in folder.glob("game.*") if path.suffix in (".dll", ".so", ".dylib")), None)
    files = list((folder / "src").glob("*.c"))
    if not summary.is_file() or not library or not files:
        return
    found = json.loads(summary.read_text(encoding="utf-8"))
    size = sum(path.stat().st_size for path in files) / 1e6
    print(f"{version}: read {found['total_instructions']:,} x86 instructions in {found['total_functions']:,} functions")
    print(f"{version}: emitted C code, {len(files)} files, {size:.0f} MB")
    print(f"{version}: emitted {machine()} machine code, {library.name}, {library.stat().st_size / 1e6:.1f} MB", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("versions", nargs="*")
    parser.add_argument("--preset", default="release")
    parser.add_argument("--program", action="store_true", help="leave the game libraries alone")
    parser.add_argument("-j", "--jobs", type=int, default=max(1, (os.cpu_count() or 4) * 3 // 4),
                        help="compilers at once (default: three quarters of the cores)")
    parser.add_argument("-D", dest="settings", action="append", default=[], metavar="NAME=VALUE")
    parser.add_argument("--fresh", action="store_true", help="let CMake check the compiler again, and build everything anew")
    parser.add_argument("--verbose", action="store_true", help="show every call of the compiler")
    parser.add_argument("--no-test", action="store_true", help="without the tests at the end")
    args = parser.parse_args()

    env = dict(os.environ)
    if sys.platform == "win32" and not shutil.which("cl"):
        env = visual_studio_environment()
    if sys.platform == "win32":
        # CMake would take a GCC that CC names or that is on the path.
        env["CC"] = env["CXX"] = "cl"
    search = env.get("PATH") or env.get("Path")
    if sys.platform != "win32":
        # tools/deps.py puts a newer CMake next to this Python when the system's is too old.
        search = env["PATH"] = f"{Path(sys.executable).parent}{os.pathsep}{search}"
    cmake = shutil.which("cmake", path=search)
    if not cmake:
        raise SystemExit("CMake not found.")

    settings = [f"-DPython3_EXECUTABLE={sys.executable}", *(f"-D{setting}" for setting in args.settings)]
    commands = [[cmake, "--preset", args.preset, *settings, *(["--fresh"] if args.fresh else [])],
                [cmake, "--build", "--preset", args.preset, "-j", str(args.jobs), *(["--verbose"] if args.verbose else [])]]
    if not args.no_test:
        commands.append([str(Path(cmake).with_name("ctest" + Path(cmake).suffix)), "--preset", args.preset])
    for command in commands:
        result = subprocess.run(command, cwd=ROOT, env=env)
        if result.returncode:
            return result.returncode
    if args.program:
        return 0
    for version in args.versions or sorted(p.parent.name for p in (HOME / "gen").glob("*/src")):
        result = subprocess.run([translator_program(ROOT / "build" / args.preset), "compile", version,
                                 "-j", str(args.jobs)])
        if result.returncode:
            return result.returncode
        emitted(version)
    return 0


if __name__ == "__main__":
    sys.exit(main())
