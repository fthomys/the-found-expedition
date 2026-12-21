"""Translate a disc of Pitfall: The Lost Expedition to C, with recomp prepare.

    python tools/recompile.py                      every disc in orig/
    python tools/recompile.py germany usa          only these versions
    python tools/recompile.py --iso path/to.iso    a disc image from elsewhere
    python tools/recompile.py --from recomp        redo this stage and the later ones

A stage whose inputs have not changed since the last run is skipped. recomp has to be
built first: python tools/build.py --program.

A version is recognised by the sha256 of its default.xbe (config/<version>.json).
Output goes to gen/<version>/, the unpacked disc to orig/<version>/. Both are
derived from the game and ignored by git.
"""

import argparse
import concurrent.futures
import json
import subprocess
import sys
from pathlib import Path

from progress import Board
from toolkit import HOME, translator_program

ROOT = Path(__file__).resolve().parent.parent
ORIG = HOME / "orig"
GEN = HOME / "gen"
CONFIG = ROOT / "config"

STAGES = ["parse", "disasm", "recomp", "arrange"]
TITLES = {"read": "Reading the disc", "unpack": "Unpacking the disc", "parse": "1/4 Parsing",
          "disasm": "2/4 Disassembly", "recomp": "3/4 Writing C code", "arrange": "4/4 Sorting it"}


def load_configs():
    configs = {}
    for path in sorted(CONFIG.glob("*.json")):
        if path.name.endswith(".seeds.json"):
            continue
        configs[path.stem] = json.loads(path.read_text(encoding="utf-8"))
    return configs


def program():
    if not (found := translator_program()):
        raise SystemExit("recomp is not built: python tools/build.py --program")
    return found


def disc_version(image):
    done = subprocess.run([program(), "disc", "version", image], capture_output=True, text=True, errors="replace")
    if done.returncode:
        raise SystemExit(f"{image}: {done.stderr.strip()}")
    return done.stdout.strip()


def prepare(arguments, name, board):
    """recomp prepare for one disc, with its steps on the board; returns the version."""
    command = [program(), "prepare", *arguments, "--home", HOME, "--no-compile"]
    process = subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace")
    shown, error = None, ""
    for line in process.stdout:
        word, _, rest = line.strip().partition(" ")
        if word == "@disc":
            name = rest
        elif word == "@step":
            if shown:
                board.finished(*shown)
            times = GEN / name / "times.json"
            usual = json.loads(times.read_text(encoding="utf-8")).get(rest) if times.exists() else None
            shown = (name, TITLES[rest])
            board.step(name, TITLES[rest], GEN / name / "recompile.log" if rest in STAGES else None, usual)
        elif word == "@error":
            error = rest.partition(" ")[2]
    if shown:
        board.finished(*shown)
    if process.wait():
        raise RuntimeError(error or f"recomp prepare ended with {process.returncode}")
    return name


def translate(args, configs, board):
    images = [Path(p).resolve() for p in args.iso]
    if not images and not all((ORIG / v / "default.xbe").exists() for v in args.versions or configs):
        images = sorted(ORIG.glob("*.iso"))
    from_images = {}
    for image in images:
        from_images.setdefault(disc_version(image), image)
    found = set(from_images) | {v for v in configs if (ORIG / v / "default.xbe").exists()}
    if args.iso and not args.versions:
        found = set(from_images)

    versions = [v for v in configs if v in (args.versions or found)]
    missing = [v for v in versions if v not in found]
    if missing or not versions:
        raise SystemExit(f"No disc found for {', '.join(missing) or 'any version'}. "
                         f"Put the ISO into {ORIG} or pass --iso.")
    later = ["--from", args.first_stage] if args.first_stage else []

    def one(version):
        installed = (ORIG / version / "default.xbe").exists()
        arguments = ["--again", version, *later] if installed or version not in from_images else [from_images[version]]
        return prepare(arguments, version, board)

    failed = False
    with concurrent.futures.ThreadPoolExecutor(len(versions)) as pool:
        jobs = {pool.submit(one, v): v for v in versions}
        for job in concurrent.futures.as_completed(jobs):
            try:
                job.result()
                board.done(jobs[job], f"up to date in gen/{jobs[job]}/src")
            except RuntimeError as error:
                failed = True
                board.done(jobs[job], str(error))
    return 1 if failed else 0


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("versions", nargs="*", help="versions to translate (default: all found)")
    parser.add_argument("--iso", action="append", default=[], help="a disc image to unpack first")
    parser.add_argument("--from", dest="first_stage", choices=STAGES)
    args = parser.parse_args()

    configs = load_configs()
    unknown = set(args.versions) - set(configs)
    if unknown:
        parser.error(f"unknown version {', '.join(sorted(unknown))}; have {', '.join(configs)}")

    with Board() as board:
        return translate(args, configs, board)


if __name__ == "__main__":
    sys.exit(main())
