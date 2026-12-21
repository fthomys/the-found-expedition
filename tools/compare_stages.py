"""Compare what our translator writes with the Python toolkit's stages it replaces.

    python tools/compare_stages.py               every disc that is translated
    python tools/compare_stages.py usa

Both work on the same disc, and every file has to be the same to the last byte. The
toolkit takes minutes, so its files stay in build/compare/ until a seed or a patch
changes. Both also unpack each image in orig/, of which only the checksums are kept.
Run it after a change in recomp/ and after an update of the toolkit.
"""

import concurrent.futures
import hashlib
import json
import re
import shutil
import sys
import tempfile
import time
from pathlib import Path

import os
import subprocess

from recompile import CONFIG, GEN, ORIG, load_configs
from toolkit import PATCHES, ROOT, commit, prepare, translator_program

OUT = ROOT / "build" / "compare"
# As recomp prepare (recomp/prepare.c) gives them.
LIFTING = ["--split", "250", "--game-name", "Pitfall: The Lost Expedition"]
# Copied from the toolkit's templates, or only of use to the toolkit itself.
NOT_COMPARED = {"recomp_types.h", ".disasm_cache.json"}


# The path of the program, which each writes in its own way, and three comments on every
# function that recomp leaves out.
LEFT_OUT = re.compile(rb'^ *"binary": .*\n|^ \* (?:Category|CC|Frame): .*\n', re.MULTILINE)


def lines_of(path):
    return LEFT_OUT.sub(b"", path.read_bytes().replace(b"\r\n", b"\n")).split(b"\n")


def files_in(folder):
    return {path.relative_to(folder).as_posix() for path in folder.rglob("*")
            if path.is_file() and path.name not in NOT_COMPARED}


def run_stage(command, log, **kwargs):
    with open(log, "a", encoding="utf-8", errors="replace") as out:
        out.write(f"$ {' '.join(map(str, command))}\n")
        out.flush()
        result = subprocess.run([str(part) for part in command], stdout=out, stderr=subprocess.STDOUT, **kwargs)
    if result.returncode:
        tail = Path(log).read_text(encoding="utf-8", errors="replace").splitlines()[-15:]
        raise RuntimeError(f"{command[0]} failed, see {log}\n" + "\n".join(tail))


def toolkit(args, log):
    """One toolkit module, run from inside its patched copy, where its package lives."""
    run_stage([sys.executable, "-m", *args], log, cwd=prepare(), env={**os.environ, "PYTHONUNBUFFERED": "1"})


def seed_files(version):
    return [path for name in ("common.seeds.json", f"{version}.seeds.json") if (path := CONFIG / name).exists()]


def toolkit_key(version):
    """What the toolkit's files depend on: its commit, the patches to its tools, the seeds."""
    seeds = "".join(path.read_text(encoding="utf-8") for path in seed_files(version))
    fixes = "".join(text for path in sorted(PATCHES.glob("*.patch"))
                    if "+++ b/tools/" in (text := path.read_text(encoding="utf-8")))
    return hashlib.sha256((commit() + version + seeds + fixes).encode()).hexdigest()


def parse(version, work, out, log, ours):
    out.mkdir(parents=True, exist_ok=True)
    xbe, target = ORIG / version / "default.xbe", out / "default_analysis.json"
    if ours:
        run_stage([translator_program(), "parse", xbe, "--json", target], log)
    else:
        toolkit(["tools.xbe_parser", xbe, "--json", target], log)


def disasm(version, work, out, log, ours):
    seeds = [arg for path in seed_files(version) for arg in ("--seed-functions", path)]
    arguments = [ORIG / version / "default.xbe", "--analysis-json", work / "default_analysis.json", "-o", out, *seeds]
    if ours:
        (out / "asm").mkdir(parents=True, exist_ok=True)
        run_stage([translator_program(), "disasm", *arguments, "--listing"], log)
    else:
        toolkit(["tools.disasm", *arguments, "-v"], log)


def lift(version, work, out, log, ours):
    xbe, found = ORIG / version / "default.xbe", work / "disasm"
    if ours:
        out.mkdir(parents=True, exist_ok=True)
        run_stage([translator_program(), "lift", xbe, "--analysis-json", work / "default_analysis.json",
                   "--functions", found / "functions.json", "--gen-dir", out, *LIFTING], log)
        return
    # The toolkit asks two more of its stages first, whose findings only go into comments.
    func_id, abi = work / "func_id", work / "abi"
    toolkit(["tools.func_id", xbe, "--functions", found / "functions.json", "--strings", found / "strings.json",
             "--xrefs", found / "xrefs.json", "-o", func_id, "-v"], log)
    toolkit(["tools.abi_analysis", xbe, "--disasm-dir", found, "--func-id-dir", func_id, "--output-dir", abi, "-v"], log)
    toolkit(["tools.recomp", xbe, "--all", "--gen-dir", out, "--output-dir", out.parent / "recomp",
             "--disasm-dir", found, "--func-id-dir", func_id, "--abi-dir", abi, *LIFTING], log)


STAGES = {"parse": parse, "disasm": disasm, "recomp": lift}


def compare(version, stage):
    work, out = GEN / version / "analysis", OUT / version / stage
    theirs, ours, stamp = out / "toolkit", out / "recomp", out / "stamp.txt"
    key = toolkit_key(version)
    if not stamp.exists() or stamp.read_text(encoding="utf-8") != key:
        shutil.rmtree(out, ignore_errors=True)
        out.mkdir(parents=True)
        STAGES[stage](version, work, theirs, out / "toolkit.log", ours=False)
        stamp.write_text(key, encoding="utf-8")
    shutil.rmtree(ours, ignore_errors=True)
    began = time.monotonic()
    STAGES[stage](version, work, ours, out / "recomp.log", ours=True)
    report = [f"{version}, {stage}: {time.monotonic() - began:.1f} s"]
    names = files_in(theirs)
    if names != files_in(ours):
        report.append(f"  only one of them writes {', '.join(sorted(names ^ files_in(ours)))}")
    for name in sorted(names & files_in(ours)):
        a, b = lines_of(theirs / name), lines_of(ours / name)
        if a != b:
            first = next((i for i, (x, y) in enumerate(zip(a, b)) if x != y), min(len(a), len(b)))
            report.append(f"  {name} differs from line {first + 1} on: {a[first:first + 1]} and {b[first:first + 1]}")
    same = len(report) == 1
    if same:
        report.append(f"  all {len(names)} files are the same")
    return same, "\n".join(report)


def checksums(folder):
    found = {}
    for path in sorted(folder.rglob("*")):
        if path.is_file():
            digest = hashlib.sha256()
            with open(path, "rb") as file:
                while part := file.read(1 << 20):
                    digest.update(part)
            found[path.relative_to(folder).as_posix()] = digest.hexdigest()
    return found


def compare_disc(image):
    out = OUT / "disc" / image.stem
    sums, stamp = out / "toolkit.json", out / "stamp.txt"
    key = f"{commit()} {image.stat().st_size} {image.stat().st_mtime_ns}"
    if not stamp.exists() or stamp.read_text(encoding="utf-8") != key:
        shutil.rmtree(out, ignore_errors=True)
        out.mkdir(parents=True)
        with tempfile.TemporaryDirectory(dir=out) as folder:
            toolkit(["tools.xiso", "unpack", image, "-o", folder], out / "toolkit.log")
            sums.write_text(json.dumps(checksums(Path(folder)), indent=1), encoding="utf-8")
        stamp.write_text(key, encoding="utf-8")
    began = time.monotonic()
    with tempfile.TemporaryDirectory(dir=out) as folder:
        run_stage([translator_program(), "disc", "unpack", image, "-o", folder], out / "recomp.log")
        ours = checksums(Path(folder))
    theirs = json.loads(sums.read_text(encoding="utf-8"))
    report = [f"{image.name}, unpacking: {time.monotonic() - began:.1f} s"]
    if set(ours) != set(theirs):
        report.append(f"  only one of them writes {', '.join(sorted(set(ours) ^ set(theirs)))}")
    report += [f"  {name} differs" for name in sorted(set(ours) & set(theirs)) if ours[name] != theirs[name]]
    same = len(report) == 1
    if same:
        report.append(f"  all {len(ours)} files are the same")
    return same, "\n".join(report)


def main():
    versions = sys.argv[1:] or [v for v in load_configs() if (GEN / v / "stamp.json").exists()]
    if not versions or not translator_program():
        raise SystemExit("Translate a disc and build the program first.")
    jobs = [lambda image=image: compare_disc(image) for image in sorted(ORIG.glob("*.iso"))]
    jobs += [lambda job=(version, stage): compare(*job) for stage in STAGES for version in versions]
    with concurrent.futures.ThreadPoolExecutor(6) as pool:
        results = list(pool.map(lambda job: job(), jobs))
    print("\n".join(report for _, report in results))
    return 0 if all(same for same, _ in results) else 1


if __name__ == "__main__":
    sys.exit(main())
