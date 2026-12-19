"""Find functions the analysis swallowed, from pointers into the middle of others.

    python tools/find_seeds.py                 list candidates of every version
    python tools/find_seeds.py germany --asm   with the code at each candidate
    python tools/find_seeds.py usa --write 0x2D5A0 0x143940
                                               add these to config/usa.seeds.json

A function reached only through a pointer has no caller the analysis can
follow. When it lies right behind code that never returns, it ends up inside
the function before it, and calling it fails at run time. This looks at every
pointer and immediate in the program that leads into code but not to a known
function. A candidate is sure when the instruction before it cannot fall
through to it, no jump or switch table leads there, and the pointer is an
operand of a known function or stands in a table next to another function's
address. Exception handlers and return addresses kept in registers are parts
of their function and not listed as sure. Look at each one before writing it:
a number that happens to equal an address still passes.

Code right behind a table is often read shifted by a few bytes, so no known
instruction starts at the function. A pointer to the bytes of push ebp;
mov ebp, esp counts there.
"""

import argparse
import bisect
import collections
import json
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LINE = re.compile(r"^\s+0x([0-9A-F]{8})\s+([0-9a-f]+)\s+(\S+)\s*([^;]*)")
IMMEDIATE = re.compile(r"(?<![\[\w+*-])0x([0-9a-f]{5,8})(?!\])")
TAKES_POINTER = {"push", "mov"}
NO_FALL_THROUGH = {"ret", "jmp", "int3"}
PADDING = {"int3", "nop"}
FRAME_SETUP = b"\x55\x8b\xec"
CPP_EXCEPTION = 0xE06D7363


def load(version):
    work = ROOT / "gen" / version / "analysis"
    analysis = json.loads((work / "default_analysis.json").read_text(encoding="utf-8"))
    functions = json.loads((work / "disasm" / "functions.json").read_text(encoding="utf-8"))
    labels = json.loads((work / "disasm" / "labels.json").read_text(encoding="utf-8"))
    xbe = (ROOT / "orig" / version / "default.xbe").read_bytes()
    code = {}
    for name in sorted({f["section"] for f in functions}):
        listing = work / "disasm" / "asm" / f"{name.lstrip('.')}.asm"
        for line in listing.read_text(encoding="utf-8").splitlines():
            if m := LINE.match(line):
                code[int(m[1], 16)] = (len(m[2]) // 2, m[3], m[4].strip())
    return analysis, functions, labels, xbe, code


def label_addresses(labels):
    entries = labels.get("labels", labels) if isinstance(labels, dict) else labels
    if isinstance(entries, dict):
        return {int(a, 16) for a in entries}
    return {int(e.get("address") or e.get("addr") or e.get("start"), 16) for e in entries}


def pointers(analysis, xbe, code, inside, is_code):
    """Addresses the program stores or passes, with where it does."""
    found = collections.defaultdict(list)
    for va, (_, mnemonic, operands) in code.items():
        if mnemonic in TAKES_POINTER:
            last = operands.rsplit(",", 1)[-1]
            for m in IMMEDIATE.finditer(last):
                if inside(target := int(m[1], 16)):
                    found[target].append(va)
    # The XDK libraries keep their tables between their own functions.
    for section in analysis["sections"]:
        base, raw = int(section["virtual_addr"], 16), int(section["raw_addr"], 16)
        for at in range(0, section["raw_size"] - 3, 4):
            value, = struct.unpack_from("<I", xbe, raw + at)
            if inside(value) and not is_code(base + at):
                found[value].append(base + at)
    return found


def ends_flow(code, order, va, returns_never):
    """Whether the instruction before va cannot continue into it."""
    before = order[bisect.bisect_left(order, va) - 1]
    size, mnemonic, operands = code[before]
    if before + size != va:
        return False
    if mnemonic in NO_FALL_THROUGH:
        return True
    # A no-return call is often followed by the pops of an epilogue that never runs.
    for _ in range(4):
        if mnemonic == "call" and operands.startswith("0x"):
            return int(operands.split()[0], 16) in returns_never
        if mnemonic not in ("pop", "nop"):
            return False
        before = order[bisect.bisect_left(order, before) - 1]
        _, mnemonic, operands = code[before]
    return False


def never_returning(functions, code, order, read_word):
    """Functions without any ret or jump out, taken as ones that do not return,
    and the one behind every throw, which has a ret but never gets there."""
    result = set()
    for f in functions:
        start, end = int(f["start"], 16), int(f["end"], 16)
        body = order[bisect.bisect_left(order, start):bisect.bisect_left(order, end)]
        names = {code[va][1] for va in body}
        if body and "ret" not in names and "jmp" not in names and "call" in names:
            result.add(start)
        if any(read_word(int(m[1], 16)) == CPP_EXCEPTION for va in body if code[va][1] == "mov"
               for m in IMMEDIATE.finditer(code[va][2])):
            result.add(start)
    return result


def candidates(version):
    analysis, functions, labels, xbe, code = load(version)
    order = sorted(code)
    starts = {int(f["start"], 16) for f in functions}
    spans = sorted((int(f["start"], 16), int(f["end"], 16)) for f in functions)
    sections = [(int(s["virtual_addr"], 16), int(s["virtual_addr"], 16) + s["raw_size"])
                for s in analysis["sections"] if s["name"] in {f["section"] for f in functions}]
    targets = label_addresses(labels)
    images = [(int(s["virtual_addr"], 16), int(s["raw_addr"], 16), s["raw_size"])
              for s in analysis["sections"]]

    def read_word(va):
        return next((struct.unpack_from("<I", xbe, raw + va - base)[0]
                     for base, raw, size in images if base <= va <= base + size - 4), None)

    stuck = never_returning(functions, code, order, read_word)

    def inside(va):
        return any(a <= va < b for a, b in sections)

    claimed = [a for a, _ in spans]
    reach = []
    for _, end in spans:
        reach.append(max(end, reach[-1] if reach else 0))

    def is_code(va):
        at = bisect.bisect_right(claimed, va) - 1
        return at >= 0 and va < reach[at]

    found = pointers(analysis, xbe, code, inside, is_code)
    holds = {source: va for va, sources in found.items() for source in sources}

    def is_reference(source, va):
        # __except blocks start by restoring esp from the frame.
        if code[va][1:] == ("mov", "esp, dword ptr [ebp - 0x18]"):
            return False
        if is_code(source) and source in code:
            # A register loaded right before leaving is an address to come back to.
            size, mnemonic, _ = code[source]
            after = code.get(source + size, (0, "", ""))[1]
            return not (mnemonic == "mov" and after in ("ret", "jmp"))
        return any(holds.get(source + step) in starts for step in (-4, 4))

    def starts_a_frame(va):
        return any(base <= va < base + size and xbe[raw + va - base:][:3] == FRAME_SETUP
                   for base, raw, size in images)

    for va, sources in sorted(found.items()):
        if va in starts:
            continue
        owner = [a for a, b in spans if a <= va < b]
        if va not in code:
            if starts_a_frame(va):
                yield va, True, owner[-1] if owner else None, sources, code, order
            continue
        if code[va][1] in PADDING:
            continue
        sources = [s for s in sources if is_reference(s, va)] or sources
        sure = (va not in targets and ends_flow(code, order, va, stuck)
                and is_reference(sources[0], va))
        yield va, sure, owner[-1] if owner else None, sources, code, order


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("versions", nargs="*")
    parser.add_argument("--asm", action="store_true")
    parser.add_argument("--all", action="store_true", help="also show the unsure ones")
    parser.add_argument("--write", nargs="+", default=[], type=lambda a: int(a, 16))
    args = parser.parse_args()

    versions = args.versions or [p.parent.parent.parent.name for p in
                                 sorted((ROOT / "gen").glob("*/analysis/disasm/functions.json"))]
    for version in versions:
        found = list(candidates(version))
        sure = [c for c in found if c[1]]
        print(f"\n{version}: {len(sure)} sure, {len(found) - len(sure)} unsure")
        for va, is_sure, owner, sources, code, order in found if args.all else sure:
            print(f"  {va:08X} {'sure  ' if is_sure else 'unsure'} inside "
                  f"{f'{owner:08X}' if owner else 'nothing '}, named at "
                  + ", ".join(f"{s:08X}" for s in sources[:4]))
            if args.asm:
                at = bisect.bisect_left(order, va)
                for line in order[at - 3:at + 5]:
                    print(f"      {'>' if line == va else ' '} {line:08X} "
                          f"{code[line][1]} {code[line][2]}")
        chosen = [c for c in found if c[0] in args.write]
        if chosen:
            path = ROOT / "config" / f"{version}.seeds.json"
            seeds = json.loads(path.read_text(encoding="utf-8")) if path.exists() else []
            known = {int(s["start"], 16) for s in seeds}
            seeds += [{"start": f"0x{va:08X}", "note": f"pointer at 0x{sources[0]:08X}"}
                      for va, _, _, sources, _, _ in chosen if va not in known]
            seeds.sort(key=lambda s: int(s["start"], 16))
            path.write_text(json.dumps(seeds, indent=2) + "\n", encoding="utf-8", newline="\n")
            print(f"  wrote {path.relative_to(ROOT)}, {len(seeds)} entries")
    return 0


if __name__ == "__main__":
    sys.exit(main())
