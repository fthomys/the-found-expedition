"""Print the tables of docs/coverage.md from the analysis in gen/<version>/.

    python tools/coverage.py            tables for every translated version
    python tools/coverage.py --gaps 20  also the largest unclaimed stretches

A code section's bytes are sorted into functions, padding (int3 and nop
between them) and the rest, which is switch tables, constants and code no
pass has found.
"""

import argparse
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PADDING = (0xCC, 0x90)


def claimed_bytes(functions, start, size):
    claimed = bytearray(size)
    for f in functions:
        a = max(int(f["start"], 16) - start, 0)
        b = min(int(f["end"], 16) - start, size)
        if a < b:
            claimed[a:b] = b"\1" * (b - a)
    return claimed


def unclaimed_runs(claimed, code):
    run = None
    for i in range(len(claimed) + 1):
        free = i < len(claimed) and not claimed[i] and code[i] not in PADDING
        if free and run is None:
            run = i
        elif not free and run is not None:
            yield run, i - run
            run = None


def load(version):
    work = ROOT / "gen" / version / "analysis"
    analysis = json.loads((work / "default_analysis.json").read_text(encoding="utf-8"))
    summary = json.loads((work / "disasm" / "summary.json").read_text(encoding="utf-8"))
    functions = json.loads((work / "disasm" / "functions.json").read_text(encoding="utf-8"))
    xbe = (ROOT / "orig" / version / "default.xbe").read_bytes()
    raw = {s["name"]: s for s in analysis["sections"]}
    return summary, functions, xbe, raw


def number(value):
    return int(value, 16) if isinstance(value, str) else value


def untranslated(version):
    """Instructions the lifter left as a no-op, by mnemonic."""
    found = {}
    for path in (ROOT / "gen" / version / "src").glob("*.c"):
        for text in re.findall(r'RECOMP_UNIMPL\("([^" ]+)', path.read_text(encoding="utf-8")):
            found[text] = found.get(text, 0) + 1
    return found


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--gaps", type=int, default=0, help="list the N largest unclaimed stretches")
    args = parser.parse_args()

    versions = [p.parent.parent.parent.name
                for p in sorted((ROOT / "gen").glob("*/analysis/disasm/summary.json"))]
    for version in versions:
        summary, functions, xbe, raw = load(version)
        print(f"\n### {version}\n")
        print("| Section | Code | Functions | Claimed | Padding | Rest | Coverage |")
        print("|---|---|---|---|---|---|---|")
        totals = [0, 0, 0, 0]
        gaps = []
        for section in summary["sections_analyzed"]:
            if not section["functions"]:
                continue
            info = raw[section["name"]]
            start = int(section["va"], 16)
            offset = number(info["raw_addr"])
            size = min(section["size"], number(info["raw_size"]))
            code = xbe[offset:offset + size]
            claimed = claimed_bytes(functions, start, size)
            used = sum(claimed)
            padding = sum(1 for c, b in zip(claimed, code) if not c and b in PADDING)
            rest = size - used - padding
            gaps += [(length, start + at, section["name"])
                     for at, length in unclaimed_runs(claimed, code)]
            for i, value in enumerate((size, section["functions"], used, padding)):
                totals[i] += value
            print(f"| `{section['name']}` | {size / 1024:.0f} KiB | {section['functions']} "
                  f"| {used / 1024:.0f} KiB | {padding / 1024:.0f} KiB | {rest / 1024:.1f} KiB "
                  f"| {100 * used / (used + rest):.1f}% |")
        size, count, used, padding = totals
        rest = size - used - padding
        print(f"| **all** | {size / 1024:.0f} KiB | {count} | {used / 1024:.0f} KiB "
              f"| {padding / 1024:.0f} KiB | {rest / 1024:.1f} KiB "
              f"| {100 * used / (used + rest):.1f}% |")
        print(f"\nInstructions: {summary['total_instructions']}. "
              f"Untranslated: {untranslated(version) or 'none'}.")
        for length, va, name in sorted(gaps, reverse=True)[:args.gaps]:
            print(f"  gap {va:#010x} {length:6} bytes in {name}")


if __name__ == "__main__":
    main()
