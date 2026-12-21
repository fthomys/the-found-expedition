"""Build the program, and the game library of each translated disc.

    python tools/build.py                  with every version in gen/
    python tools/build.py germany          with one version
    python tools/build.py --preset abi-check germany
    python tools/build.py --program        only the program, which holds no game
    python tools/build.py -j 6             fewer compilers at once
    python tools/build.py -D FE_STATIC_OPENSSL=ON      a CMake setting, as the packages use

On Windows this sets up the Visual Studio compiler itself, so it works from
any shell. The program ends up in build/<preset>/bin/, a library in gen/<version>/.
"""

import argparse
import os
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


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("versions", nargs="*")
    parser.add_argument("--preset", default="release")
    parser.add_argument("--program", action="store_true", help="leave the game libraries alone")
    parser.add_argument("-j", "--jobs", type=int, default=max(1, (os.cpu_count() or 4) * 3 // 4),
                        help="compilers at once (default: three quarters of the cores)")
    parser.add_argument("-D", dest="settings", action="append", default=[], metavar="NAME=VALUE")
    args = parser.parse_args()

    env = dict(os.environ)
    if sys.platform == "win32" and not shutil.which("cl"):
        env = visual_studio_environment()
    search = env.get("PATH") or env.get("Path")
    if sys.platform != "win32":
        # tools/deps.py puts a newer CMake next to this Python when the system's is too old.
        search = env["PATH"] = f"{Path(sys.executable).parent}{os.pathsep}{search}"
    cmake = shutil.which("cmake", path=search)
    if not cmake:
        raise SystemExit("CMake not found.")

    settings = [f"-DPython3_EXECUTABLE={sys.executable}", *(f"-D{setting}" for setting in args.settings)]
    for command in ([cmake, "--preset", args.preset, *settings],
                    [cmake, "--build", "--preset", args.preset, "-j", str(args.jobs)]):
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
    return 0


if __name__ == "__main__":
    sys.exit(main())
