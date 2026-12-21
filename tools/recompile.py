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
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from arrange_code import arrange, read_hooks
from progress import Board
from toolkit import HOME, PATCHES, commit, packed, prepare, translator_key, translator_program

ROOT = Path(__file__).resolve().parent.parent
ORIG = HOME / "orig"
GEN = HOME / "gen"
CONFIG = ROOT / "config"

STAGES = ["parse", "disasm", "recomp", "arrange"]
# 250 functions a file: larger units can run the compiler out of memory.
LIFTING = ["--split", "250", "--game-name", "Pitfall: The Lost Expedition"]
TITLES = ["Parsing", "Disassembly", "Writing C code", "Sorting it"]


class UnknownDisc(SystemExit):
    """A disc image whose default.xbe is none of ours."""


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
    raise UnknownDisc(f"{xbe}: unknown default.xbe (sha256 {digest}).\nSupported: {known}")


def run_stage(command, shown, log, **kwargs):
    with open(log, "a", encoding="utf-8", errors="replace") as out:
        out.write(f"$ {' '.join(map(str, shown))}\n")
        out.flush()
        result = subprocess.run([str(part) for part in command], stdout=out, stderr=subprocess.STDOUT, **kwargs)
    if result.returncode:
        tail = Path(log).read_text(encoding="utf-8", errors="replace").splitlines()[-15:]
        raise RuntimeError(f"{shown[0]} failed, see {log}\n" + "\n".join(tail))


def toolkit(args, log):
    """Run one toolkit module from inside its patched copy, where its package lives."""
    # As this one was started: a player's copy ignores other packages and writes nothing.
    flags = [flag for flag, on in (("-Xutf8", sys.flags.utf8_mode), ("-B", sys.dont_write_bytecode),
                                   ("-s", sys.flags.no_user_site)) if on]
    # Unbuffered, because the live lines read this log.
    run_stage([sys.executable, *flags, "-m", *args], args, log, cwd=prepare(),
              env={**os.environ, "PYTHONUNBUFFERED": "1"})


def disasm_arguments(version, work, out):
    """The same for the toolkit's module and for our program."""
    seeds = [arg for path in seed_files(version) for arg in ("--seed-functions", path)]
    return [ORIG / version / "default.xbe", "--analysis-json", work / "default_analysis.json", "-o", out, *seeds]


def lift_arguments(version, work, out):
    return [ORIG / version / "default.xbe", "--analysis-json", work / "default_analysis.json",
            "--functions", work / "disasm" / "functions.json", "--gen-dir", out, *LIFTING]


def toolkit_lift(version, work, out, log):
    """The toolkit asks two more of its stages first. What they find goes into comments, and
    which functions have a frame, which recomp takes from the disassembly."""
    xbe, disasm, func_id, abi = ORIG / version / "default.xbe", work / "disasm", work / "func_id", work / "abi"
    toolkit(["tools.func_id", xbe, "--functions", disasm / "functions.json", "--strings", disasm / "strings.json",
             "--xrefs", disasm / "xrefs.json", "-o", func_id, "-v"], log)
    toolkit(["tools.abi_analysis", xbe, "--disasm-dir", disasm, "--func-id-dir", func_id, "--output-dir", abi, "-v"],
            log)
    toolkit(["tools.recomp", xbe, "--all", "--gen-dir", out, "--output-dir", out.parent / "recomp",
             "--disasm-dir", disasm, "--func-id-dir", func_id, "--abi-dir", abi, *LIFTING], log)


def toolkit_parse(version, work, out, log):
    out.mkdir(parents=True, exist_ok=True)
    toolkit(["tools.xbe_parser", ORIG / version / "default.xbe", "--json", out / "default_analysis.json"], log)


def own_parse(version, work, out, log):
    out.mkdir(parents=True, exist_ok=True)
    command = [translator_program(), "parse", ORIG / version / "default.xbe", "--json", out / "default_analysis.json"]
    run_stage(command, ["recomp", *command[1:]], log)


def toolkit_disasm(version, work, out, log):
    toolkit(["tools.disasm", *disasm_arguments(version, work, out), "-v"], log)


def own_disasm(version, work, out, log):
    (out / "asm").mkdir(parents=True, exist_ok=True)
    # With it the toolkit would take our files for its own, whatever the seeds were.
    (out / ".disasm_cache.json").unlink(missing_ok=True)
    # 140 MB to read in, which only our tools for development do.
    listing = [] if packed() else ["--listing"]
    command = [translator_program(), "disasm", *disasm_arguments(version, work, out), *listing]
    run_stage(command, ["recomp", *command[1:]], log)


def own_lift(version, work, out, log):
    out.mkdir(parents=True, exist_ok=True)
    command = [translator_program(), "lift", *lift_arguments(version, work, out)]
    run_stage(command, ["recomp", *command[1:]], log)


# The stages that recomp/ took over. Both write the same (tools/compare_stages.py).
OWN = {"parse": own_parse, "disasm": own_disasm, "recomp": own_lift}
TOOLKITS = {"parse": toolkit_parse, "disasm": toolkit_disasm, "recomp": toolkit_lift}
# The toolkit may know code that recomp does not; a program that recomp cannot read is broken.
FALLBACK = ("disasm", "recomp")


def run_translator(stage, version, work, out, log):
    """With the toolkit where recomp is not built, or met something it does not know."""
    if translator_program():
        try:
            OWN[stage](version, work, out, log)
            return
        except RuntimeError:
            if stage not in FALLBACK:
                raise
            shutil.rmtree(out, ignore_errors=True)
            with open(log, "a", encoding="utf-8") as file:
                file.write("recomp cannot do this, so the toolkit does\n")
    TOOLKITS[stage](version, work, out, log)


def recognise(iso, configs):
    """Which version a disc image holds."""
    if program := translator_program():
        done = subprocess.run([program, "disc", "version", iso], capture_output=True, text=True, errors="replace")
        if done.returncode == 4:
            raise UnknownDisc(done.stderr.strip())
        if done.returncode:
            raise RuntimeError(done.stderr.strip() or f"recomp disc ended with {done.returncode}")
        return done.stdout.strip()
    with tempfile.TemporaryDirectory(dir=ORIG, prefix=".probe-") as probe:
        toolkit(["tools.xiso", "get", iso, "default.xbe", "-o", probe], Path(probe) / "log.txt")
        return identify(Path(probe) / "default.xbe", configs)


def partial_folder(version):
    return ORIG / f".unpacking-{version}"


def unpack(iso, version):
    """Unpack a disc image into orig/<version>/, which is there only when it is complete."""
    partial = partial_folder(version)
    shutil.rmtree(partial, ignore_errors=True)
    log = GEN / f"{version}-unpack.log"
    if program := translator_program():
        run_stage([program, "disc", "unpack", iso, "-o", partial], ["recomp", "disc", "unpack", iso, "-o", partial], log)
    else:
        toolkit(["tools.xiso", "unpack", iso, "-o", partial], log)
    shutil.rmtree(ORIG / version, ignore_errors=True)
    partial.rename(ORIG / version)


def import_iso(iso, configs, board):
    """Unpack a disc image into orig/<version>/ and return the version."""
    ORIG.mkdir(exist_ok=True)
    board.step("disc", f"Reading {Path(iso).name}")
    version = recognise(iso, configs)
    board.finished("disc", f"Reading {Path(iso).name}")
    if not (ORIG / version / "default.xbe").exists():
        GEN.mkdir(exist_ok=True)
        board.step(version, "Unpacking the disc")
        unpack(iso, version)
        board.finished(version, "Unpacking the disc")
    return version


def stage_keys(version, translator=""):
    """What each stage's result depends on, as one hash per stage."""
    seeds = "".join(p.read_text(encoding="utf-8") for p in seed_files(version))
    fixes = "".join(text for path in sorted(PATCHES.glob("*.patch"))
                    if "+++ b/tools/" in (text := path.read_text(encoding="utf-8")))
    analysis = hashlib.sha256((commit() + version + seeds + fixes + translator).encode()).hexdigest()
    own = (ROOT / "tools" / "arrange_code.py").read_text(encoding="utf-8")
    arranged = f"{analysis} {sorted(read_hooks(version).items())} {own}"
    return {**dict.fromkeys(STAGES, analysis),
            "recomp": hashlib.sha256(f"{analysis} without hooks".encode()).hexdigest(),
            "arrange": hashlib.sha256(arranged.encode()).hexdigest()}


def seed_files(version):
    return [path for name in ("common.seeds.json", f"{version}.seeds.json")
            if (path := CONFIG / name).exists()]


def recompile(version, first_stage, board):
    out = GEN / version
    work = out / "analysis"
    work.mkdir(parents=True, exist_ok=True)
    log = out / "recompile.log"
    stamp = out / "stamp.json"
    done = json.loads(stamp.read_text(encoding="utf-8")) if stamp.exists() else {}
    keys = stage_keys(version, translator_key())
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
        if stage == "parse":
            run_translator(stage, version, work, work, log)
        elif stage == "disasm":
            run_translator(stage, version, work, work / "disasm", log)
        elif stage == "recomp":
            shutil.rmtree(work / "code", ignore_errors=True)
            run_translator(stage, version, work, work / "code", log)
        elif program := translator_program():
            command = [program, "arrange", work / "code", out / "src", version]
            run_stage(command, ["recomp", *command[1:]], log)
        else:
            arrange(work / "code", out / "src", version)
        done[stage] = keys[stage]
        stamp.write_text(json.dumps(done, indent=2), encoding="utf-8")
        times[stage] = round(board.finished(version, title))
        times_file.write_text(json.dumps(times, indent=2), encoding="utf-8")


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
        jobs = {pool.submit(recompile, v, args.first_stage, board): v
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

    prepare()
    configs = load_configs()
    unknown = set(args.versions) - set(configs)
    if unknown:
        parser.error(f"unknown version {', '.join(sorted(unknown))}; have {', '.join(configs)}")

    with Board() as board:
        return translate(args, configs, board)


if __name__ == "__main__":
    sys.exit(main())
