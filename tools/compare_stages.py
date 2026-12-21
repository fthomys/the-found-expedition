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

import recompile
from toolkit import ROOT, commit, translator_program

OUT = ROOT / "build" / "compare"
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


def compare(version, stage):
    work, out = recompile.GEN / version / "analysis", OUT / version / stage
    theirs, ours, stamp = out / "toolkit", out / "recomp", out / "stamp.txt"
    key = recompile.stage_keys(version)[stage]
    if not stamp.exists() or stamp.read_text(encoding="utf-8") != key:
        shutil.rmtree(out, ignore_errors=True)
        out.mkdir(parents=True)
        recompile.TOOLKITS[stage](version, work, theirs, out / "toolkit.log")
        stamp.write_text(key, encoding="utf-8")
    shutil.rmtree(ours, ignore_errors=True)
    began = time.monotonic()
    recompile.OWN[stage](version, work, ours, out / "recomp.log")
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
            recompile.toolkit(["tools.xiso", "unpack", image, "-o", folder], out / "toolkit.log")
            sums.write_text(json.dumps(checksums(Path(folder)), indent=1), encoding="utf-8")
        stamp.write_text(key, encoding="utf-8")
    began = time.monotonic()
    with tempfile.TemporaryDirectory(dir=out) as folder:
        recompile.run_stage([translator_program(), "disc", "unpack", image, "-o", folder],
                            ["recomp", "disc", "unpack", image, "-o", folder], out / "recomp.log")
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
    versions = sys.argv[1:] or [v for v in recompile.load_configs() if (recompile.GEN / v / "stamp.json").exists()]
    if not versions or not translator_program():
        raise SystemExit("Translate a disc and build the program first.")
    jobs = [lambda image=image: compare_disc(image) for image in sorted(recompile.ORIG.glob("*.iso"))]
    jobs += [lambda job=(version, stage): compare(*job) for stage in recompile.OWN for version in versions]
    with concurrent.futures.ThreadPoolExecutor(6) as pool:
        results = list(pool.map(lambda job: job(), jobs))
    print("\n".join(report for _, report in results))
    return 0 if all(same for same, _ in results) else 1


if __name__ == "__main__":
    sys.exit(main())
