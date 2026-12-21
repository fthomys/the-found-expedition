"""Show the engine's data sets of named records, such as the menus.

    python tools/quick_data.py usa                      the files in quickdat.arc
    python tools/quick_data.py usa ui                   the types in one and how many of each
    python tools/quick_data.py usa ui UIDDMenuDef       the names of a type's records
    python tools/quick_data.py usa ui UIDDMenuDef PauseOptionsMain      what is in some of them

The layout is in docs/game-notes/menus.md. Fields have no names on the disc, so a record
is a list of words: a pointer shows what it points to, everything else its value
as a whole number and as a float.
"""

import struct
import sys
from pathlib import Path

from resource_names import find_names, name_hash, read_index

ROOT = Path(__file__).resolve().parent.parent
TABLE, ROW = 0x30, 20


class QuickData:
    def __init__(self, data):
        self.data = data
        self.base = struct.unpack_from("<I", data, 0x2C)[0]
        self.types = {}
        count, = struct.unpack_from("<I", data, TABLE + 4)
        for row in range(TABLE + 8, TABLE + 8 + ROW * count, ROW):
            name, records, names, entries, size = struct.unpack_from("<5I", data, row)
            # Records without names belong to others, which point to them.
            listed = ([self.text(word) for word in self.words(names, entries)] if names
                      else [str(i) for i in range(entries)])
            self.types[self.text(name)] = (records, size, listed)

    def is_pointer(self, word):
        return self.base <= word < self.base + len(self.data) - TABLE

    def at(self, pointer):
        return pointer - self.base + TABLE

    def words(self, pointer, count):
        return struct.unpack_from(f"<{count}I", self.data, self.at(pointer))

    def text(self, pointer):
        start = self.at(pointer)
        end = self.data.find(b"\0", start, start + 200)
        raw = self.data[start:end] if end >= 0 else b""
        return raw.decode("ascii") if raw and all(32 <= c < 127 for c in raw) else None

    def record_at(self, pointer):
        """Type and name of the record that begins there."""
        for kind, (records, size, names) in self.types.items():
            index, rest = divmod(pointer - records, size)
            if not rest and 0 <= index < len(names):
                return f"{kind}::{names[index]}"
        return None

    def describe(self, word):
        if self.is_pointer(word):
            text = self.record_at(word) or self.text(word)
            return f"-> {text!r}" if text else f"-> {word:08X}"
        number, = struct.unpack("<f", struct.pack("<I", word))
        signed = word - (word >> 31 << 32)
        small = f"{signed}" if abs(signed) < 1 << 20 else f"{word:08X}"
        return f"{small}  {number:g}" if 1e-6 < abs(number) < 1e9 else small


def load(version):
    folder = ROOT / "orig" / version
    entries = read_index(folder / "index.ind")["QuickDatas"]
    return folder, entries, (folder / "quickdat.arc").read_bytes()


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    version, *rest = sys.argv[1:]
    folder, entries, archive = load(version)
    if not rest:
        for value, name in sorted(find_names(folder, entries).items(), key=lambda item: item[1]):
            print(f"{entries[value][1]:8}  {name}")
        return
    offset, size = entries[name_hash(rest[0])]
    quick = QuickData(archive[offset:offset + size])
    if len(rest) == 1:
        for kind, (records, size, names) in quick.types.items():
            print(f"{len(names):5} x {size:4} bytes at {records:08X}  {kind}")
    elif len(rest) == 2:
        print("\n".join(map(str, quick.types[rest[1]][2])))
    else:
        records, size, names = quick.types[rest[1]]
        for name in rest[2:]:
            start = records + size * names.index(name)
            print(f"{rest[1]}::{name} at {start:08X}")
            for i, word in enumerate(quick.words(start, size // 4)):
                print(f"  +{4 * i:02X}  {quick.describe(word)}")


if __name__ == "__main__":
    main()
