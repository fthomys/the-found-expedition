"""List the functions the game offers to its own scripts, with name and address.

    python tools/script_functions.py usa                  every function
    python tools/script_functions.py germany usa Save     those with "Save" in the name

The program holds them in tables with four words a row: name, parameters,
kind of result and address. The same name stands for the same job on every
disc, so this also finds the German address of a function known in the US one.
"""

import re
import struct
import sys
from pathlib import Path

from resource_names import name_hash

ROOT = Path(__file__).resolve().parent.parent
# In the order of discs[] in runtime/disc.c, which the setting `disc` counts in.
VERSIONS = ("germany", "europe", "usa", "france")
NAME = re.compile(rb"[A-Za-z_][A-Za-z0-9_]{2,63}\0")
PARAMETERS = re.compile(rb"[0-9a-zA-Z*|]{1,16}\0")


class Program:
    def __init__(self, path):
        self.data = path.read_bytes()
        base, = struct.unpack_from("<I", self.data, 0x104)
        count, headers = struct.unpack_from("<II", self.data, 0x11C)
        self.sections = []
        for index in range(count):
            flags, address, size, raw, raw_size, name = struct.unpack_from(
                "<6I", self.data, headers - base + 56 * index)
            name = self.data[name - base:self.data.index(b"\0", name - base)].decode()
            self.sections.append((name, address, raw, raw_size))

    def offset(self, address):
        for _, start, raw, size in self.sections:
            if start <= address < start + size:
                return raw + address - start
        return None

    def text(self, address, pattern):
        offset = self.offset(address)
        match = pattern.match(self.data, offset) if offset is not None else None
        return match.group()[:-1].decode() if match else None

    def section(self, wanted):
        return next(entry[1:] for entry in self.sections if entry[0] == wanted)

    def script_functions(self):
        """Rows (name, parameters, result, address, place of the row)."""
        code, _, code_size = self.section(".text")
        start, raw, size = self.section(".data")
        for place in range(0, size - 15, 4):
            name, parameters, result, function = struct.unpack_from("<4I", self.data, raw + place)
            if result > 0xFF or not code <= function < code + code_size:
                continue
            name, parameters = self.text(name, NAME), self.text(parameters, PARAMETERS)
            if name and parameters:
                yield name, parameters, result, function, start + place

    def encode_call(self, text):
        """StartLevel:a01, set:NAME:VALUE, poke:ADDRESS:WORD, peek:ADDRESS:OFFSET,
        key:w+space:1500, mouse:200:0, point:0.5:0.3 or finger:1:down:0.9:0.8 as runtime/script.c reads it."""
        wanted, *arguments = text.split(":")
        if wanted in ("set", "poke", "peek", "key", "mouse", "point", "finger"):
            return " ".join([wanted, *arguments])
        for name, parameters, _, function, _ in self.script_functions():
            parameters = parameters.replace("0", "")
            if name.lower() == wanted.lower() and len(parameters) == len(arguments):
                return ":".join([f"{function:08X}", *map(encode_argument, parameters, arguments)])
        raise SystemExit(f"no script function {wanted} with {len(arguments)} arguments")


def encode_argument(kind, text):
    if kind == "s":
        return "'" + text
    if kind in "fv":
        return "/".join(struct.pack(">f", float(word)).hex() for word in text.split("/"))
    if kind == "i":
        return f"{int(text, 0) & 0xFFFFFFFF:08X}"
    if kind == "p":     # an address, as FindInstance and GetHarryPointer answer it
        return f"{int(text, 16):08X}"
    # Everything else is a resource, known by the hash of its name.
    return f"{name_hash(text):08X}"


def main():
    versions = [word for word in sys.argv[1:] if word in VERSIONS]
    filters = [word.lower() for word in sys.argv[1:] if word not in VERSIONS]
    if not versions:
        sys.exit(__doc__)
    for version in versions:
        rows = list(Program(ROOT / "orig" / version / "default.xbe").script_functions())
        shown = [row for row in rows
                 if not filters or any(word in row[0].lower() for word in filters)]
        print(f"{version}: {len(shown)} of {len(rows)}")
        for name, parameters, result, function, place in shown:
            kind = chr(result) if 32 < result < 127 else "-"
            print(f"  0x{function:08X}  {name:40} {parameters:12} {kind}  row 0x{place:08X}")


if __name__ == "__main__":
    main()
