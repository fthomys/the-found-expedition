"""Find the names behind the hashes in the disc's directory, index.ind.

    python tools/resource_names.py usa              how many names are known per category
    python tools/resource_names.py usa Levels       one category: hash, offset, size, name
    python tools/resource_names.py usa Levels Scripts > names.txt

The directory holds only a CRC-32 of each name. The scripts and data on the
disc spell most names out, so every word found there is hashed and compared.
"""

import re
import struct
import sys
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
WORD = re.compile(rb"[A-Za-z0-9_][A-Za-z0-9_\-. ]{2,60}")
# Pictures, films and sound: large, and without names.
WITHOUT_WORDS = {"movies.arc", "textures.arc", "samples.arc", "audiostr.arc", "audiostr.xwb"}


def name_hash(name):
    """Eight hex digits are a hash already: not every name is spelled out on the disc."""
    if re.fullmatch("[0-9A-Fa-f]{8}", name):
        return int(name, 16)
    return zlib.crc32(name.upper().encode("latin-1"))


def read_index(path):
    """{category: {hash: (offset, size)}}"""
    data = path.read_bytes()
    count, = struct.unpack_from("<I", data)
    places = struct.unpack_from(f"<{count}I", data, 4)
    categories = {}
    for name_at, table in zip(places[0::2], places[1::2]):
        entries, = struct.unpack_from("<I", data, table)
        hashes = struct.unpack_from(f"<{entries}I", data, table + 4)
        rows = struct.iter_unpack("<II", data[table + 4 + 4 * entries:table + 4 + 12 * entries])
        name = data[name_at:data.index(b"\0", name_at)].decode("latin-1")
        categories[name] = dict(zip(hashes, rows))
    return categories


def find_names(folder, wanted):
    names = {}
    for path in sorted(folder.iterdir()):
        if path.name.lower() in WITHOUT_WORDS or not path.is_file():
            continue
        for word in set(WORD.findall(path.read_bytes())):
            for candidate in {word, word.rsplit(b".", 1)[0]}:
                value = zlib.crc32(candidate.upper())
                if value in wanted:
                    names.setdefault(value, candidate.decode("latin-1").lower())
    return names


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    folder = ROOT / "orig" / sys.argv[1]
    categories = read_index(folder / "index.ind")
    names = find_names(folder, {value for rows in categories.values() for value in rows})
    for category in sys.argv[2:]:
        for value, (offset, size) in sorted(categories[category].items(),
                                            key=lambda row: names.get(row[0], "~")):
            print(f"{value:08X} {offset:10} {size:9}  {names.get(value, '?')}")
    if not sys.argv[2:]:
        for category, rows in categories.items():
            print(f"{category:14} {sum(value in names for value in rows):5} of {len(rows)}")


if __name__ == "__main__":
    main()
