"""List the developers' values the game registers at its start, with their addresses.

    python tools/tweaks.py                  the disc played last, else the first in orig/
    python tools/tweaks.py europe

Reads the function that registers them (docs/game-notes.md#tuning-values) out of the
disc's default.xbe: each value is `push kind; push name; push address; mov ecx,
registry; call register`. Prints the function, the registry, the register function
and per value its name, address, kind and the value in the program, if it has one.
"""

import re
import struct
import sys

from run import ROOT, take_version
from script_functions import Program


def main():
    version, _ = take_version(sys.argv[1:])
    program = Program(ROOT / "orig" / version / "default.xbe")
    code, raw, size = program.section(".text")
    text = program.data[raw:raw + size]
    name_at = program.data.find(b"d:\\tweak.txt\x00")
    name = next(start + name_at - place for _, start, place, length in program.sections
                if place <= name_at < place + length)
    first = re.search(rb"\x68" + struct.pack("<I", name) + rb"\xB9(....)\xE8", text, re.S)
    if not first:
        sys.exit("the function that registers the values is not where it was expected")
    registry, = struct.unpack("<I", first.group(1))
    rows = list(re.finditer(rb"\x6A(.)\x68(....)\x68(....)\xB9" + re.escape(first.group(1)) + rb"\xE8(....)",
                            text[first.start():first.start() + 0x1000], re.S))
    end = first.start() + rows[0].end()
    register = (code + end + struct.unpack("<i", rows[0].group(4))[0]) & 0xFFFFFFFF
    print(f"{version}: function {code + first.start():08X}, registry {registry:08X}, register {register:08X}")
    for row in rows:
        kind = row.group(1)[0]
        name_address, address = struct.unpack("<II", row.group(2) + row.group(3))
        place = program.offset(name_address)
        label = program.data[place:program.data.index(b"\0", place)].decode()
        value = program.offset(address)
        shown = f"{struct.unpack_from('<f', program.data, value)[0]:g}" if value is not None and kind == 2 else ""
        print(f"  {label:32s} {address:08X}  kind {kind}  {shown}")


if __name__ == "__main__":
    main()
