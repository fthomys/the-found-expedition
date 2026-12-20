"""Print the machine code of functions, or find who uses an address.

    python tools/show_code.py usa 2ABEB0 14F790       these functions, with their callers
    python tools/show_code.py germany --refs 4390F4   places that hold or name the address
    python tools/show_code.py usa --words 455EA0 8    eight words of data there

Needs the listings of a translation in gen/<version>/analysis/disasm/asm/.
"""

import argparse
import re
import struct
import sys
from pathlib import Path

from run import take_version
from script_functions import Program

ROOT = Path(__file__).resolve().parent.parent
LINE = re.compile(r"^  0x([0-9A-F]{8})  [0-9a-f]+\s+(.*?)\s*$")


def listings(version):
    for path in sorted((ROOT / "gen" / version / "analysis" / "disasm" / "asm").glob("*.asm")):
        function = None
        for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
            if line.startswith("; Function:"):
                function = line.split()[-1]
            yield function, line


def show(version, addresses):
    wanted = {f"sub_{address:08X}" for address in addresses}
    last = None
    for function, line in listings(version):
        if function not in wanted:
            continue
        if function != last:
            print(f"\n{function}")
            last = function
        if line.startswith("; Called by"):
            print(line[:200])
        elif (found := LINE.match(line)) and found[2] != "int3":
            print(f"  {found[1]}  {re.sub(' +', ' ', found[2])}")


def references(version, address):
    program = Program(ROOT / "orig" / version / "default.xbe")
    pattern = struct.pack("<I", address)
    for name, start, raw, size in program.sections:
        at = program.data.find(pattern, raw, raw + size)
        while at >= 0:
            print(f"  bytes at {start + at - raw:08X} in {name}")
            at = program.data.find(pattern, at + 1, raw + size)
    named = re.compile(rf"\b0x{address:x}\b")
    for function, line in listings(version):
        if (found := LINE.match(line)) and named.search(found[2]):
            print(f"  {function}  {found[1]}  {re.sub(' +', ' ', found[2])}")


def words(version, address, count):
    program = Program(ROOT / "orig" / version / "default.xbe")
    for place in range(address, address + 4 * count, 4):
        value, = struct.unpack_from("<I", program.data, program.offset(place))
        text = program.text(value, re.compile(rb"[\x20-\x7E]{3,60}\0")) or ""
        print(f"  {place:08X}  +{place - address:<4X} {value:08X}  {text}")


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("addresses", nargs="*", metavar="[VERSION] ADDRESS")
    parser.add_argument("--refs", type=lambda text: int(text, 16), metavar="ADDRESS")
    parser.add_argument("--words", nargs=2, metavar=("ADDRESS", "COUNT"))
    args = parser.parse_args()
    args.version, rest = take_version(args.addresses)
    args.addresses = [int(text, 16) for text in rest]
    if args.addresses:
        show(args.version, args.addresses)
    if args.refs is not None:
        references(args.version, args.refs)
    if args.words:
        words(args.version, int(args.words[0], 16), int(args.words[1]))


if __name__ == "__main__":
    sys.exit(main())
