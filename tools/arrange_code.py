"""Sort the translated functions into files that change as little as possible.

    python tools/arrange_code.py FROM TO        as tools/recompile.py does it

The translator puts 250 functions into each file and declares all 36,000 in one
header. One function more or less then moves the borders of every file behind it and
changes the header, and the compiler starts all over, ten minutes for three
versions. Here a file holds the functions of 16 KiB of the program, whatever
their number, and declares only what it calls. A file that stays the same is not
written, so that only what a change touches is compiled again.
"""

import re
import sys
from pathlib import Path

BYTES = 0x4000
BLOCK = re.compile(r"^/\*\*\n \* \w+\n \* Original: 0x([0-9A-F]{8})", re.MULTILINE)
NAME = re.compile(r"\b(?:sub_[0-9A-F]{8}(?:_gen)?|xbe_entry_point)\b")


def write(path, text):
    if not path.exists() or path.read_text(encoding="utf-8") != text:
        path.write_text(text, encoding="utf-8", newline="\n")


def blocks(text):
    """(address, code) of each function in a file of the translator."""
    starts = [(m.start(), int(m[1], 16)) for m in BLOCK.finditer(text)]
    ends = [start for start, _ in starts[1:]] + [len(text)]
    return [(address, text[start:end].rstrip() + "\n\n")
            for (start, address), end in zip(starts, ends)]


def arrange(source, target):
    files, others = {}, {}
    for path in sorted(source.iterdir()):
        text = path.read_text(encoding="utf-8")
        if not re.fullmatch(r"recomp_\d+\.c", path.name):
            others[path.name] = text
            continue
        found = blocks(text)
        functions, = re.search(r"Functions: (\d+)", text).groups()
        if len(found) != int(functions):
            raise RuntimeError(f"{path} has {functions} functions, {len(found)} were recognised")
        for address, code in found:
            files.setdefault(address // BYTES * BYTES, []).append((address, code))

    target.mkdir(parents=True, exist_ok=True)
    wanted = set(others)
    for name, text in others.items():
        # The number of functions is in the banner.
        write(target / name, re.sub(r"^ \* \d+ functions, ", " * ", text, flags=re.MULTILINE))
    for start, functions in files.items():
        body = "".join(code for _, code in sorted(functions))
        names = sorted(set(NAME.findall(body)))
        head = (f"/* The game's code from 0x{start:08X} on, made by tools/recompile.py. */\n"
                "#define RECOMP_GENERATED_CODE\n"
                '#include "recomp_types.h"\n'
                "#include <math.h>\n\n"
                + "".join(f"void {name}(void);\n" for name in names) + "\n")
        wanted.add(f"code_{start:08X}.c")
        write(target / f"code_{start:08X}.c", head + body)
    for path in target.iterdir():
        if path.name not in wanted:
            path.unlink()


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    arrange(Path(sys.argv[1]), Path(sys.argv[2]))
