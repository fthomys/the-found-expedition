"""Check what is about to be committed: python tools/check.py

Fails on em or en dashes, on relative Markdown links that lead nowhere, on
Python that does not compile, and on tracked files that look like the game.
"""

import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DASHES = re.compile("[\N{EN DASH}\N{EM DASH}]")
LINK = re.compile(r"\]\(([^)\s]+)\)")
GAME_FILE = re.compile(r"\.(xbe|iso|xiso|arc|ind|xwb|xsb|xmv|xbx|bmp|wav|exe|dll)$|^(orig|gen|build)/",
                       re.IGNORECASE)


def anchors(markdown):
    for line in markdown.splitlines():
        if line.startswith("#"):
            title = re.sub(r"[^\w\- ]", "", line.lstrip("#").strip().lower())
            yield title.replace(" ", "-")


def main():
    listed = subprocess.run(["git", "ls-files", "-co", "--exclude-standard"], cwd=ROOT,
                            capture_output=True, text=True, check=True).stdout.splitlines()
    problems = [f"{name}: looks like a game file" for name in listed if GAME_FILE.search(name)]
    for name in listed:
        path = ROOT / name
        # Other people's files stay as they are.
        if not path.is_file() or name == "LICENSE" or name.startswith("third_party/"):
            continue
        try:
            text = path.read_text(encoding="utf-8")
        except UnicodeDecodeError:
            continue
        for number, line in enumerate(text.splitlines(), 1):
            if DASHES.search(line):
                problems.append(f"{name}:{number}: em or en dash")
        if name.endswith(".py"):
            try:
                compile(text, name, "exec")
            except SyntaxError as error:
                problems.append(f"{name}:{error.lineno}: {error.msg}")
        if name.endswith(".md"):
            for target in LINK.findall(text):
                if re.match(r"[a-z]+:", target):
                    continue
                file, _, anchor = target.partition("#")
                linked = (path.parent / file).resolve() if file else path
                if not linked.exists():
                    problems.append(f"{name}: dead link {target}")
                elif anchor and linked.suffix == ".md" and \
                        anchor not in anchors(linked.read_text(encoding="utf-8")):
                    problems.append(f"{name}: no heading for {target}")
    print("\n".join(problems) or f"{len(listed)} files checked, nothing to complain about")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
