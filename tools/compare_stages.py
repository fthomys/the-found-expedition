"""Compare what our translator writes with the Python toolkit's stage it replaces.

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
DISASM = ["functions.json", "xrefs.json", "labels.json", "strings.json", "summary.json"]


def lines_of(path):
    """Without the line with the path of the program, which each writes in its own way."""
    return [line for line in path.read_bytes().replace(b"\r\n", b"\n").split(b"\n") if b'"binary"' not in line]


def compare(version):
    work, out = recompile.GEN / version / "analysis", OUT / version
    theirs, ours, stamp = out / "toolkit", out / "recomp", out / "stamp.txt"
    key = recompile.stage_keys(version)["disasm"]
    report = []
    if not stamp.exists() or stamp.read_text(encoding="utf-8") != key:
        shutil.rmtree(out, ignore_errors=True)
        out.mkdir(parents=True)
        recompile.toolkit(["tools.disasm", *recompile.disasm_arguments(version, work, theirs)], out / "toolkit.log")
        stamp.write_text(key, encoding="utf-8")
    shutil.rmtree(ours, ignore_errors=True)
    began = time.monotonic()
    recompile.own_disasm(version, work, ours, out / "recomp.log")
    report.append(f"{version}: {time.monotonic() - began:.1f} s")
    same = True
    for name in [*DISASM, *(f"asm/{path.name}" for path in sorted((theirs / "asm").glob("*.asm")))]:
        a, b = lines_of(theirs / name), lines_of(ours / name)
        if a != b:
            first = next((i for i, (x, y) in enumerate(zip(a, b)) if x != y), min(len(a), len(b)))
            report.append(f"  {name} differs from line {first + 1} on: {a[first:first + 1]} and {b[first:first + 1]}")
            same = False
    if same:
        report.append("  every file is the same")
    return same, "\n".join(report)


def main():
    versions = sys.argv[1:] or [v for v in recompile.load_configs() if (recompile.GEN / v / "stamp.json").exists()]
    if not versions or not translator_program():
        raise SystemExit("Translate a disc and build the program first.")
    with concurrent.futures.ThreadPoolExecutor(len(versions)) as pool:
        results = list(pool.map(compare, versions))
    print("\n".join(report for _, report in results))
    return 0 if all(same for same, _ in results) else 1


if __name__ == "__main__":
    sys.exit(main())
