"""Translate a disc of Pitfall: The Lost Expedition to C.

    python tools/recompile.py                      every disc in orig/
    python tools/recompile.py germany usa          only these versions
    python tools/recompile.py --iso path/to.iso    a disc image from elsewhere
    python tools/recompile.py --from recomp        redo this stage and the later ones

A stage whose inputs have not changed since the last run is skipped.

A version is recognised by the sha256 of its default.xbe (config/<version>.json).
Output goes to gen/<version>/, the unpacked disc to orig/<version>/. Both are
derived from the game and ignored by git.
"""

import argparse
import concurrent.futures
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from arrange_code import arrange
from progress import Board

ROOT = Path(__file__).resolve().parent.parent
TOOLKIT = ROOT / "xboxrecomp"
ORIG = ROOT / "orig"
GEN = ROOT / "gen"
CONFIG = ROOT / "config"

STAGES = ["parse", "disasm", "func_id", "abi", "recomp"]
TITLES = ["Parsing", "Disassembly", "Function ID", "Calling conventions", "Writing C code"]


def load_configs():
    configs = {}
    for path in sorted(CONFIG.glob("*.json")):
        if path.name.endswith(".seeds.json"):
            continue
        configs[path.stem] = json.loads(path.read_text(encoding="utf-8"))
    return configs


def sha256(path):
    digest = hashlib.sha256()
    with open(path, "rb") as f:
        while chunk := f.read(1 << 20):
            digest.update(chunk)
    return digest.hexdigest()


def identify(xbe, configs):
    digest = sha256(xbe)
    for name, config in configs.items():
        if config["xbe_sha256"] == digest:
            return name
    known = ", ".join(c["title"] for c in configs.values())
    raise SystemExit(f"{xbe}: unknown default.xbe (sha256 {digest}).\nSupported: {known}")


def toolkit(args, log):
    """Run one toolkit module from inside the submodule, where its package lives."""
    with open(log, "a", encoding="utf-8", errors="replace") as out:
        out.write(f"$ python -m {' '.join(map(str, args))}\n")
        out.flush()
        # Unbuffered, because the live lines read this log.
        result = subprocess.run([sys.executable, "-m", *map(str, args)], cwd=TOOLKIT,
                                env={**os.environ, "PYTHONUNBUFFERED": "1"},
                                stdout=out, stderr=subprocess.STDOUT)
    if result.returncode:
        tail = Path(log).read_text(encoding="utf-8", errors="replace").splitlines()[-15:]
        raise RuntimeError(f"{args[0]} failed, see {log}\n" + "\n".join(tail))


def import_iso(iso, configs, board):
    """Unpack a disc image into orig/<version>/ and return the version."""
    ORIG.mkdir(exist_ok=True)
    board.step("disc", f"Reading {Path(iso).name}")
    with tempfile.TemporaryDirectory(dir=ORIG, prefix=".probe-") as probe:
        toolkit(["tools.xiso", "get", iso, "default.xbe", "-o", probe], Path(probe) / "log.txt")
        version = identify(Path(probe) / "default.xbe", configs)
    board.finished("disc", f"Reading {Path(iso).name}")
    target = ORIG / version
    if not (target / "default.xbe").exists():
        GEN.mkdir(exist_ok=True)
        board.step(version, "Unpacking the disc")
        toolkit(["tools.xiso", "unpack", iso, "-o", target], GEN / f"{version}-unpack.log")
        board.finished(version, "Unpacking the disc")
    return version


def stage_keys(version):
    """What each stage's result depends on, as one hash per stage."""
    commit = subprocess.run(["git", "rev-parse", "HEAD"], cwd=TOOLKIT,
                            capture_output=True, text=True).stdout.strip()
    seeds = "".join(p.read_text(encoding="utf-8") for p in seed_files(version))
    # Only which functions are written by hand matters to the translator, not how.
    manual = (ROOT / "runtime" / f"manual_{version}.c").read_text(encoding="utf-8")
    overrides = " ".join(sorted(set(re.findall(r"sub_[0-9A-F]{8}\w*", manual))))
    analysis = hashlib.sha256((commit + version + seeds).encode()).hexdigest()
    recomp = hashlib.sha256((analysis + overrides + "arranged").encode()).hexdigest()
    return {stage: recomp if stage == "recomp" else analysis for stage in STAGES}


def seed_files(version):
    return [path for name in ("common.seeds.json", f"{version}.seeds.json")
            if (path := CONFIG / name).exists()]


def list_unoptimized(version, config):
    """Name the generated files CMake has to build without optimisation."""
    wanted = [f"void sub_{int(va, 16):08X}(void)\n{{" for va in config.get("unoptimized", [])]
    files = [path.name for path in sorted((GEN / version / "src").glob("code_*.c"))
             if any(head in path.read_text(encoding="utf-8") for head in wanted)]
    if len(files) < len(wanted):
        raise RuntimeError(f"config/{version}.json lists an unoptimized function that does not exist")
    (GEN / version / "unoptimized.txt").write_text("\n".join(files), encoding="utf-8")


def recompile(version, config, first_stage, board):
    xbe = ORIG / version / "default.xbe"
    out = GEN / version
    work = out / "analysis"
    work.mkdir(parents=True, exist_ok=True)
    log = out / "recompile.log"
    analysis = work / "default_analysis.json"
    disasm, func_id, abi = work / "disasm", work / "func_id", work / "abi"

    seeds = [arg for path in seed_files(version) for arg in ("--seed-functions", path)]

    commands = {
        "parse": ["tools.xbe_parser", xbe, "--json", analysis],
        "disasm": ["tools.disasm", xbe, "--analysis-json", analysis, "-o", disasm, "-v", *seeds],
        "func_id": ["tools.func_id", xbe, "--functions", disasm / "functions.json",
                    "--strings", disasm / "strings.json", "--xrefs", disasm / "xrefs.json",
                    "-o", func_id, "-v"],
        "abi": ["tools.abi_analysis", xbe, "--disasm-dir", disasm, "--func-id-dir", func_id,
                "--output-dir", abi, "-v"],
        # 250 functions a file: larger units can run the compiler out of memory.
        "recomp": ["tools.recomp", xbe, "--all", "--split", "250", "--gen-dir", work / "code",
                   "--output-dir", work / "recomp", "--disasm-dir", disasm,
                   "--func-id-dir", func_id, "--abi-dir", abi,
                   "--exclude-manual", ROOT / "runtime" / f"manual_{version}.c",
                   "--game-name", "Pitfall: The Lost Expedition"],
    }
    stamp = out / "stamp.json"
    done = json.loads(stamp.read_text(encoding="utf-8")) if stamp.exists() else {}
    keys = stage_keys(version)
    stale = [stage for stage in STAGES if done.get(stage) != keys[stage]]
    first = min((STAGES.index(s) for s in stale + ([first_stage] if first_stage else [])),
                default=len(STAGES))
    if first < len(STAGES):
        log.write_text("", encoding="utf-8")
    times_file = out / "times.json"
    times = json.loads(times_file.read_text(encoding="utf-8")) if times_file.exists() else {}
    for number, stage in enumerate(STAGES[first:], first + 1):
        title = TITLES[number - 1]
        board.step(version, f"{number}/{len(STAGES)} {title}", log, times.get(stage))
        done.pop(stage, None)
        stamp.write_text(json.dumps(done, indent=2), encoding="utf-8")
        if stage == "recomp":
            shutil.rmtree(work / "code", ignore_errors=True)
        toolkit(commands[stage], log)
        if stage == "recomp":
            arrange(work / "code", out / "src")
        done[stage] = keys[stage]
        stamp.write_text(json.dumps(done, indent=2), encoding="utf-8")
        times[stage] = round(board.finished(version, title))
        times_file.write_text(json.dumps(times, indent=2), encoding="utf-8")
    listed = out / "unoptimized.txt"
    if first < len(STAGES) or not listed.exists() or \
            listed.stat().st_mtime < (CONFIG / f"{version}.json").stat().st_mtime:
        list_unoptimized(version, config)


def translate(args, configs, board):
    isos = [Path(p).resolve() for p in args.iso]
    if not isos and not all((ORIG / v / "default.xbe").exists() for v in args.versions or configs):
        isos = sorted(ORIG.glob("*.iso"))
    found = {import_iso(iso, configs, board) for iso in isos}
    found |= {v for v in configs if (ORIG / v / "default.xbe").exists()}
    if args.iso and not args.versions:
        found = {v for v in found if v in {import_iso(i, configs, board) for i in isos}}

    versions = [v for v in configs if v in (args.versions or found)]
    missing = [v for v in versions if v not in found]
    if missing or not versions:
        raise SystemExit(f"No disc found for {', '.join(missing) or 'any version'}. "
                         f"Put the ISO into {ORIG} or pass --iso.")
    for version in versions:
        actual = identify(ORIG / version / "default.xbe", configs)
        if actual != version:
            raise SystemExit(f"orig/{version} holds the {actual} version.")

    failed = False
    with concurrent.futures.ThreadPoolExecutor(len(versions)) as pool:
        jobs = {pool.submit(recompile, v, configs[v], args.first_stage, board): v
                for v in versions}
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
