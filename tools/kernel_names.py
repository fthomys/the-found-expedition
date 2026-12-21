"""Write recomp/kernel_names.c, the names of the Xbox kernel's exports by ordinal.

    python tools/kernel_names.py

They come from the toolkit's xbe_parser, whose names `recomp parse` has to give the
kernel imports. Run it after an update of the toolkit; tools/compare_stages.py shows
when the names differ.
"""

import importlib.util
import sys

from toolkit import ROOT, prepare

TARGET = ROOT / "recomp" / "kernel_names.c"


def main():
    if len(sys.argv) > 1:
        sys.exit(__doc__)
    source = prepare() / "tools" / "xbe_parser" / "xbe_parser.py"
    spec = importlib.util.spec_from_file_location("xbe_parser", source)
    parser = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(parser)
    names = parser.KERNEL_EXPORTS
    lines = ["/* The Xbox kernel's exports by ordinal, made by tools/kernel_names.py from the toolkit. */\n",
             '#include "recomp.h"\n\n',
             f"const char *const kernel_names[{max(names) + 1}] = {{\n",
             *(f'    [{ordinal}] = "{name}",\n' for ordinal, name in sorted(names.items())),
             "};\n",
             "const size_t kernel_name_count = sizeof kernel_names / sizeof *kernel_names;\n"]
    TARGET.write_text("".join(lines), encoding="utf-8", newline="\n")
    print(f"{TARGET.relative_to(ROOT)}: {len(names)} names")


if __name__ == "__main__":
    main()
