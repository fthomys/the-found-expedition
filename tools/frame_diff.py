"""Which draws one FE_GPU_BATCHES list has that another has not.

    python tools/frame_diff.py build/runs/visit/keep-off.txt build/runs/visit/keep-on.txt
    python tools/frame_diff.py OFF ON --program 80A92AA6     and how many of that program each has

Draws are compared without their constants, which move with the camera, so what an effect
adds stands out: take one list without it and one with it, at the same place. The names of
the programs are those of tools/vertex_program.py.
"""

import argparse
import collections
import re
from pathlib import Path

CONSTANT = re.compile(r"\s+c\d+ ")


def draws(path):
    found, current = [], None
    for line in Path(path).read_text(encoding="utf-8", errors="replace").splitlines():
        if line.startswith("draw"):
            current = [line]
            found.append(current)
        elif current is not None:
            current.append(line)
    return found


def shape(draw):
    return tuple(line for line in draw if not CONSTANT.match(line))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("without", type=Path)
    parser.add_argument("with_it", type=Path, metavar="with")
    parser.add_argument("--program", help="its name as the list writes it")
    args = parser.parse_args()

    before, after = draws(args.without), draws(args.with_it)
    left = collections.Counter(shape(draw) for draw in before)
    extra = []
    for draw in after:
        if left[shape(draw)]:
            left[shape(draw)] -= 1
        else:
            extra.append(draw)
    print(f"{len(before)} draws without, {len(after)} with, {len(extra)} only with:")
    for kind, count in collections.Counter(shape(draw) for draw in extra).most_common():
        print(f"{count:4} x " + "\n       ".join(kind))
    if args.program:
        wanted = f"program {args.program.upper()}"
        print(f"{wanted}: {sum(wanted in d[0] for d in before)} without, {sum(wanted in d[0] for d in after)} with")
        sample = next((d for d in after if wanted in d[0]), None)
        if sample:
            print("its constants:\n" + "\n".join(line for line in sample if CONSTANT.match(line)))


if __name__ == "__main__":
    main()
