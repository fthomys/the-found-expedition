"""Sort the translated functions into files that change as little as possible.

    python tools/arrange_code.py FROM TO usa        as tools/recompile.py does it

The translator puts 250 functions into each file and declares all 36,000 in one
header. One function more or less then moves the borders of every file behind it and
changes the header, and the compiler starts all over. Here a file holds the functions
of 16 KiB of the program, whatever their number, and declares only what it calls. A
file that stays the same is not written, so that only what a change touches is
compiled again.

Our hooks (runtime/manual_<version>.c) go in here as well, as variables the program
fills: the translator never hears of them, and a new hook changes one file.
"""

import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BYTES = 0x4000
BLOCK = re.compile(r"^/\*\*\n \* \w+\n \* Original: 0x([0-9A-F]{8})", re.MULTILINE)
NAME = re.compile(r"\b(?:sub_[0-9A-F]{8}|xbe_entry_point)\b")
HOOK = re.compile(r"^\s*HOOK_(ENTER|REPLACE)\(0x([0-9A-F]{8}),", re.MULTILINE)
# The report of a call to nowhere uses stdio, which a library does not have.
STUB_REPORT = re.compile(r"#include <stdio\.h>.*?fflush\(stderr\); \} \} while \(0\)\n", re.DOTALL)
# The patched ones are used, from build/toolkit.
LEFT_OUT = {"recomp_types.h"}


def read_hooks(version):
    """{address: whether it replaces the function}, from the table in our C file."""
    text = (ROOT / "runtime" / f"manual_{version}.c").read_text(encoding="utf-8")
    return {int(address, 16): kind == "REPLACE" for kind, address in HOOK.findall(text)}


def write(path, text):
    if not path.exists() or path.read_text(encoding="utf-8") != text:
        path.write_text(text, encoding="utf-8", newline="\n")


def blocks(text):
    """(address, code) of each function in a file of the translator."""
    starts = [(m.start(), int(m[1], 16)) for m in BLOCK.finditer(text)]
    ends = [start for start, _ in starts[1:]] + [len(text)]
    return [(address, text[start:end].rstrip() + "\n\n")
            for (start, address), end in zip(starts, ends)]


def add_hook(address, code, replaces):
    head = f"void sub_{address:08X}(void)\n{{\n"
    if code.count(head) != 1:
        raise RuntimeError(f"no function to hook at {address:08X}")
    hook = f"library_hook_{address:08X}"
    call = f"    extern void (*{hook})(void);\n    {hook}();\n"
    if not replaces:
        return code.replace(head, head + call)
    return (code.replace(head, f"void sub_{address:08X}_original(void)\n{{\n")
            + f"{head}{call}}}\n\n")


def hook_table(hooks):
    lines = ["/* Our hooks, made by tools/arrange_code.py. Until the program fills them, the game\n"
             " * runs as it is. */\n"
             '#include "game_library.h"\n\nstatic void nothing(void) {}\n\n']
    rows = []
    for address, replaces in sorted(hooks.items()):
        name = f"{address:08X}"
        if replaces:
            lines.append(f"extern void sub_{name}_original(void);\n")
        original = f"sub_{name}_original" if replaces else "nothing"
        lines.append(f"GuestFunction library_hook_{name} = {original};\n")
        rows.append(f"    {{ 0x{name}u, {int(replaces)}, &library_hook_{name}, {original} }},\n")
    # An array of nothing is not C: the last row ends the table.
    return "".join(lines) + "\nconst GameLibraryHook library_hooks[] = {\n" + "".join(rows) \
        + "    { 0 }\n};\n"


def arrange(source, target, version):
    hooks = read_hooks(version)
    config = json.loads((ROOT / "config" / f"{version}.json").read_text(encoding="utf-8"))
    files, others = {}, {}
    for path in sorted(source.iterdir()):
        if path.name in LEFT_OUT:
            continue
        text = path.read_text(encoding="utf-8")
        if not re.fullmatch(r"recomp_\d+\.c", path.name):
            others[path.name] = text
            continue
        found = blocks(text)
        functions, = re.search(r"Functions: (\d+)", text).groups()
        if len(found) != int(functions):
            raise RuntimeError(f"{path} has {functions} functions, {len(found)} were recognised")
        for address, code in found:
            files.setdefault(address // BYTES * BYTES, {})[address] = code
    for address, replaces in hooks.items():
        part = files.get(address // BYTES * BYTES, {})
        if address not in part:
            raise RuntimeError(f"runtime/manual_{version}.c hooks {address:08X}, where no function starts")
        part[address] = add_hook(address, part[address], replaces)

    name = "recomp_stubs_unresolved.c"
    if name in others:
        others[name], count = STUB_REPORT.subn(
            "void library_unresolved(uint32_t va);\n"
            "#define RECOMP_STUB_HIT(va) library_unresolved(va)\n", others[name])
        if count != 1:
            raise RuntimeError(f"{name} does not look as expected")
    others["library_hooks.c"] = hook_table(hooks)
    others["library_info.h"] = f'#define LIBRARY_XBE_SHA256 "{config["xbe_sha256"]}"\n'

    target.mkdir(parents=True, exist_ok=True)
    wanted = set(others)
    for name, text in others.items():
        # The number of functions is in the banner.
        write(target / name, re.sub(r"^ \* \d+ functions, ", " * ", text, flags=re.MULTILINE))
    for start, functions in files.items():
        body = "".join(code for _, code in sorted(functions.items()))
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
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    arrange(Path(sys.argv[1]), Path(sys.argv[2]), sys.argv[3])
