"""Names, titles and contents of a disc's levels.

    python tools/level_info.py                           every level: name or hash, and its title
    python tools/level_info.py --with scorpion bats      levels whose data names all of these, and how often
    python tools/level_info.py a63 --words               the names in one level's data, such as instances
    python tools/level_info.py usa                       another disc than the one played

The titles are the ones players read, from the data set `levels`
(docs/game-notes.md#quickdatarc). Instance names are what DamageInstance and other script
functions take; a level with a test name such as 0-Characters is no part of the game.
"""

import argparse
import re
import struct
import sys

from quick_data import load
from resource_names import find_names, name_hash, read_index
from run import ROOT, take_version

TEXT = re.compile(rb"[ -~]{4,64}")


def titles(version):
    """{hash: title} from the LevelDescription records."""
    _, entries, archive = load(version)
    offset, size = entries[name_hash("levels")]
    data = archive[offset:offset + size]
    word = lambda at: struct.unpack_from("<I", data, at)[0]
    base, second_at = word(0x2C), word(0x1C)
    second = (base + word(8) + 7) & ~7
    first = lambda pointer: pointer - base + 0x30
    in_second = lambda pointer: pointer - second + second_at
    records = count = step = 0
    for row in range(0x38, 0x38 + 20 * word(0x34), 20):
        if data[first(word(row)):first(word(row)) + 16] == b"LevelDescription":
            records, count, step = first(word(row + 4)), word(row + 12), word(row + 16)
    found = {}
    for record in range(records, records + step * count, step):
        title = ""
        if word(record + 0x44):
            text = in_second(word(in_second(word(record + 0x44))))
            end = text
            while 0 <= end < len(data) - 1 and data[end:end + 2] != b"\0\0":
                end += 2
            title = data[text:end].decode("utf-16-le", "replace")
        found[word(record + 4)] = title
    return found


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("names", nargs="*", metavar="[VERSION] [LEVEL]")
    parser.add_argument("--with", dest="words", nargs="+", default=[], metavar="WORD")
    parser.add_argument("--words", dest="show_words", action="store_true")
    args = parser.parse_args()
    args.version, rest = take_version(args.names)
    args.level = rest[0] if rest else None

    disc = ROOT / "orig" / args.version
    levels = read_index(disc / "index.ind")["Levels"]
    names, named = find_names(disc, set(levels)), titles(args.version)
    data = (disc / "levels.arc").read_bytes()
    label = lambda value: names.get(value, f"{value:08X}")
    if args.level:
        value = name_hash(args.level)
        if value not in levels:
            sys.exit(f"no level {args.level}")
        offset, size = levels[value]
        print(f"{args.level} {value:08X} {named.get(value, '')}, {size} bytes")
        if args.show_words:
            for text in dict.fromkeys(m.group().decode() for m in TEXT.finditer(data[offset:offset + size])):
                if sum(c.isalpha() for c in text) >= 4:
                    print("  " + text)
        return
    for value in sorted(levels, key=lambda v: label(v)):
        offset, size = levels[value]
        content = data[offset:offset + size].lower()
        counts = [content.count(word.lower().encode()) for word in args.words]
        if all(counts):
            extra = "  " + "  ".join(f"{w} {c}" for w, c in zip(args.words, counts)) if args.words else ""
            print(f"{label(value):22} {value:08X}  {named.get(value, '')}{extra}")


if __name__ == "__main__":
    main()
