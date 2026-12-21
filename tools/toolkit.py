"""Make the patched copy of the toolkit in build/toolkit: python tools/toolkit.py

xboxrecomp/ is someone else's project and stays as it is. The fixes in
patches/xboxrecomp/ go into this copy, which the translator, the program and the game
libraries are all made from. Only files that differ are written, so that a new patch
compiles only what it touches.
"""

import filecmp
import hashlib
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / "xboxrecomp"
PATCHES = ROOT / "patches" / "xboxrecomp"
TOOLKIT = ROOT / "build" / "toolkit"
STATE = ".state"
# Where orig/ and gen/ are: here, or in the folder FE_HOME names.
HOME = Path(os.environ.get("FE_HOME") or ROOT)


def packed():
    """Whether this is a player's copy (tools/translator.py), which has the patched toolkit only."""
    return not SOURCE.is_dir()


def translator_program(build=None):
    """Our own translator (recomp/), from build/release or another preset; None where it is not built."""
    name = "recomp.exe" if sys.platform == "win32" else "recomp"
    if packed():
        found = [ROOT / "bin" / name]
    else:
        found = [build / "bin" / name] if build else [ROOT / "build" / "release" / "bin" / name,
                                                       *sorted((ROOT / "build").glob(f"*/bin/{name}"))]
    return next((program for program in found if program.exists()), None)


def translator_key():
    """Changes with the sources of recomp. A player's copy has it from tools/translator.py."""
    if packed():
        return (ROOT / "recomp.key").read_text(encoding="utf-8")
    sources = sorted((ROOT / "recomp").glob("*.[ch]"))
    return hashlib.sha256("".join(p.read_text(encoding="utf-8") for p in sources).encode()).hexdigest()


def commit():
    if packed():
        return (TOOLKIT / STATE).read_text(encoding="utf-8").splitlines()[0]
    return subprocess.run(["git", "rev-parse", "HEAD"], cwd=SOURCE, capture_output=True,
                          text=True, check=True).stdout.strip()


def apply(patch, folder):
    # The ceiling keeps git from taking the copy for a part of this repository, where it
    # would skip the files without a word.
    done = subprocess.run(["git", "apply", "--ignore-whitespace", "--verbose", patch], cwd=folder,
                          env={**os.environ, "GIT_CEILING_DIRECTORIES": str(Path(folder).parent)},
                          capture_output=True, text=True)
    if done.returncode or "Applied patch" not in done.stderr:
        raise SystemExit(f"{patch} does not apply to the toolkit:\n{done.stderr}")


def synchronise(new, old):
    files = {path.relative_to(new) for path in new.rglob("*") if path.is_file()}
    for path in [p for p in old.rglob("*") if p.is_file()]:
        if path.relative_to(old) not in files and "__pycache__" not in path.parts:
            path.unlink()
    for name in files:
        if not (old / name).exists() or not filecmp.cmp(new / name, old / name, shallow=False):
            (old / name).parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(new / name, old / name)


def prepare():
    """Bring the copy up to date and return its folder."""
    if packed():
        return TOOLKIT
    patches = sorted(PATCHES.glob("*.patch"))
    state = "\n".join([commit(), *(hashlib.sha256(p.read_bytes()).hexdigest() for p in patches)])
    stamp = TOOLKIT / STATE
    if stamp.exists() and stamp.read_text(encoding="utf-8") == state:
        return TOOLKIT
    TOOLKIT.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=TOOLKIT.parent, prefix=".toolkit-") as folder:
        new = Path(folder) / "toolkit"
        shutil.copytree(SOURCE, new, ignore=shutil.ignore_patterns(".git", "docs", "__pycache__"))
        for patch in patches:
            apply(patch, new)
        stamp.unlink(missing_ok=True)
        synchronise(new, TOOLKIT)
    stamp.write_text(state, encoding="utf-8")
    return TOOLKIT


if __name__ == "__main__":
    if len(sys.argv) > 1:
        sys.exit(__doc__)
    print(prepare())
