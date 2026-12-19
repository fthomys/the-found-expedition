"""Find the same code or function in the other versions.

    python tools/find_same.py germany 0x36B930 0x141230

Compares the instructions from the address on, up to 24 of them, with every
number that could be an address masked out. One match per version is an
answer; several mean the code is too common to tell them apart this way.
"""

import argparse
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LINE = re.compile(r"^\s+0x([0-9A-F]{8})\s+([0-9a-f]+)\s+(\S+)\s*([^;]*)")
ADDRESS = re.compile(r"0x[0-9a-f]{5,8}")


def load(version):
    code = []
    for listing in sorted((ROOT / "gen" / version / "analysis" / "disasm" / "asm").glob("*.asm")):
        for line in listing.read_text(encoding="utf-8").splitlines():
            if m := LINE.match(line):
                code.append((int(m[1], 16), m[3] + " " + ADDRESS.sub("*", m[4].strip())))
    return code


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("version")
    parser.add_argument("addresses", nargs="+", type=lambda a: int(a, 16))
    parser.add_argument("--length", type=int, default=24, help="instructions to compare")
    args = parser.parse_args()

    others = [p.name for p in sorted((ROOT / "gen").iterdir())
              if p.name != args.version and (p / "analysis" / "disasm" / "asm").is_dir()]
    here = load(args.version)
    index = {va: i for i, (va, _) in enumerate(here)}
    code = {name: load(name) for name in others}
    failed = False
    for address in args.addresses:
        if address not in index:
            print(f"{address:08X}: no instruction starts there in {args.version}")
            failed = True
            continue
        at = index[address]
        pattern = []
        for _, text in here[at:at + args.length]:
            if text.startswith("int3"):
                break
            pattern.append(text)
        results = []
        for name in others:
            texts = [text for _, text in code[name]]
            hits = [code[name][i][0] for i in range(len(texts) - len(pattern) + 1)
                    if texts[i] == pattern[0] and texts[i:i + len(pattern)] == pattern]
            failed |= len(hits) != 1
            results.append(f"{name} " + (", ".join(f"{h:08X}" for h in hits[:4]) or "none")
                           + (f" and {len(hits) - 4} more" if len(hits) > 4 else ""))
        print(f"{address:08X} ({len(pattern)} instructions): " + "; ".join(results))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
