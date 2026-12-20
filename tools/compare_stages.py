"""Compare what our translator writes with the Python toolkit's stages it replaces.

    python tools/compare_stages.py               every disc that is translated
    python tools/compare_stages.py usa

Both work on the same disc, and every file has to be the same to the last byte. The
toolkit takes minutes, so its files stay in build/compare/ until a seed or a patch
changes. Run it after a change in recomp/ and after an update of the toolkit.
"""

import concurrent.futures
import shutil
import sys
import time

import recompile
from toolkit import ROOT, translator_program

OUT = ROOT / "build" / "compare"
TOOLKIT = {"disasm": ("tools.disasm", recompile.disasm_arguments),
           "recomp": ("tools.recomp", recompile.toolkit_lift_arguments)}
# Copied from the toolkit's templates, or only of use to the toolkit itself.
NOT_COMPARED = {"recomp_types.h", ".disasm_cache.json"}


def lines_of(path):
    """Without the line with the path of the program, which each writes in its own way."""
    return [line for line in path.read_bytes().replace(b"\r\n", b"\n").split(b"\n") if b'"binary"' not in line]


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
        module, arguments = TOOLKIT[stage]
        recompile.toolkit([module, *arguments(version, work, theirs)], out / "toolkit.log")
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


def main():
    versions = sys.argv[1:] or [v for v in recompile.load_configs() if (recompile.GEN / v / "stamp.json").exists()]
    if not versions or not translator_program():
        raise SystemExit("Translate a disc and build the program first.")
    jobs = [(version, stage) for stage in TOOLKIT for version in versions]
    with concurrent.futures.ThreadPoolExecutor(6) as pool:
        results = list(pool.map(lambda job: compare(*job), jobs))
    print("\n".join(report for _, report in results))
    return 0 if all(same for same, _ in results) else 1


if __name__ == "__main__":
    sys.exit(main())
