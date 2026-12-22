"""Put pictures of test runs next to each other in one file, at half size.

    python tools/compare_pictures.py 60 70                  seconds 60 and 70 of every version
    python tools/compare_pictures.py 70 --versions usa      of one version
    python tools/compare_pictures.py --files a.png b.png --columns 2

The seconds are those of tools/run.py's pictures in build/runs/<version>/, one
line per version. The result is build/runs/compare.png, which git ignores.
"""

import argparse
import struct
import sys
import zlib
from pathlib import Path

from run import write_png
from run import unpacked
from script_functions import VERSIONS

ROOT = Path(__file__).resolve().parent.parent
RUNS = ROOT / "build" / "runs"


def read_png(path):
    """Rows of a picture that write_png made: RGB, one byte each, no filter."""
    data = path.read_bytes()
    width, height = struct.unpack_from(">II", data, 16)
    at, packed = 8, b""
    while at < len(data):
        length, = struct.unpack_from(">I", data, at)
        if data[at + 4:at + 8] == b"IDAT":
            packed += data[at + 8:at + 8 + length]
        at += 12 + length
    raw, stride = zlib.decompress(packed), 3 * width + 1
    return [raw[y * stride + 1:(y + 1) * stride] for y in range(height)]


def half(rows):
    return [b"".join(row[x:x + 3] for x in range(0, len(row), 6)) for row in rows[::2]]


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("seconds", nargs="*", type=int)
    parser.add_argument("--versions", nargs="+", choices=VERSIONS, default=unpacked())
    parser.add_argument("--files", nargs="+", type=Path, default=[])
    parser.add_argument("--columns", type=int)
    args = parser.parse_args()

    files = args.files or [RUNS / version / f"shot-{second:04d}.png"
                           for version in args.versions for second in args.seconds]
    if not files:
        parser.error("name seconds or --files")
    columns = args.columns or len(args.seconds) or len(files)
    pictures = [half(read_png(path)) if path.exists() else [b""] for path in files]
    lines = []
    for at in range(0, len(pictures), columns):
        line = pictures[at:at + columns]
        width = max(len(picture[0]) for picture in line)
        for y in range(max(map(len, line))):
            lines.append(b"".join((picture[y] if y < len(picture) else b"").ljust(width, b"\0")
                                  for picture in line))
    widest = max(map(len, lines))
    RUNS.mkdir(parents=True, exist_ok=True)
    write_png(RUNS / "compare.png", widest // 3, [line.ljust(widest, b"\0") for line in lines])
    print(RUNS / "compare.png")


if __name__ == "__main__":
    sys.exit(main())
