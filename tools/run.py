"""Run a built version without a window and report what happened.

    python tools/run.py germany                     until it ends, 60 s at most
    python tools/run.py germany europe usa          side by side, one folder each
    python tools/run.py usa --until "Movies"        stop at the first matching log line
    python tools/run.py usa --threads 10           print every thread's calls every 10 s
    python tools/run.py usa --env RECOMP_WAIT_LOG=1
    python tools/run.py usa --seeds                 add functions the run discovered
    python tools/run.py usa --window                with the window, for looking at it
    python tools/run.py usa --arg=--render-scale --arg=2     options of the program itself
    python tools/run.py usa --call 50000:StartSaveUi --call 60000:LoadLevel:b01
                                                    call functions of the game's scripts,
                                                    named by tools/script_functions.py

Log, saves and a picture a second go to build/runs/<version>/, which git ignores.
The pictures show the game's artwork: look at them, never commit them.
"""

import argparse
import collections
import os
import re
import shutil
import struct
import subprocess
import sys
import threading
import time
import zlib
from pathlib import Path

from script_functions import VERSIONS, Program

ROOT = Path(__file__).resolve().parent.parent


def player_folder():
    """Where the program keeps a player's settings, as runtime/options.c says."""
    if sys.platform == "win32":
        return Path(os.environ.get("LOCALAPPDATA", ".")) / "The Found Expedition"
    if sys.platform == "darwin":
        return Path.home() / "Library" / "Application Support" / "The Found Expedition"
    return Path(os.environ.get("XDG_DATA_HOME") or Path.home() / ".local" / "share") / "the-found-expedition"


def version_here():
    """The disc the player plays, else the first one unpacked in orig/."""
    unpacked = [v for v in VERSIONS if (ROOT / "orig" / v / "default.xbe").exists()]
    settings = player_folder() / "settings.ini"
    played = re.search(r"^disc = ([123])$", settings.read_text(errors="replace"), re.M) if settings.is_file() else None
    if played and VERSIONS[int(played[1]) - 1] in unpacked:
        return VERSIONS[int(played[1]) - 1]
    if not unpacked:
        sys.exit("no disc in orig/: put an image there and run tools/recompile.py")
    return unpacked[0]


def take_version(words):
    """A version named first, else the one here; then the other words."""
    if words and words[0] in VERSIONS:
        return words[0], list(words[1:])
    return version_here(), list(words)
NOTEWORTHY = re.compile(r"\[(CRASH|UNIMPL|STUB|WAIT|WATCHDOG|ICALL)\]|not found in dispatch|"
                        r"unimplemented|unhandled|NOT FOUND|missing", re.IGNORECASE)


def read_bmp(path):
    """Width and the rows of an uncompressed picture, top first, as RGB."""
    data = path.read_bytes()
    offset, = struct.unpack_from("<I", data, 10)
    width, height = struct.unpack_from("<ii", data, 18)
    bits, = struct.unpack_from("<H", data, 28)
    step, stride = bits // 8, (width * bits // 8 + 3) & ~3
    rows = []
    for y in range(abs(height)):
        row = offset + stride * (abs(height) - 1 - y if height > 0 else y)
        pixels = data[row:row + width * step]
        rgb = bytearray(3 * width)
        rgb[0::3], rgb[1::3], rgb[2::3] = pixels[2::step], pixels[1::step], pixels[0::step]
        rows.append(bytes(rgb))
    return width, rows


def write_png(path, width, rows):
    def chunk(kind, body):
        return (struct.pack(">I", len(body)) + kind + body
                + struct.pack(">I", zlib.crc32(kind + body)))

    path.write_bytes(
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", struct.pack(">IIBBBBB", width, len(rows), 8, 2, 0, 0, 0))
        + chunk(b"IDAT", zlib.compress(b"".join(b"\0" + row for row in rows), 6))
        + chunk(b"IEND", b""))


def convert_pictures(folder):
    """Turn the pictures into PNGs, and at most 24 of them into sheet.png."""
    pictures = sorted(folder.glob("shot-*.bmp"))
    step = max(1, -(-len(pictures) // 24))
    columns, lines = 6, []
    for number, path in enumerate(pictures):
        try:
            width, rows = read_bmp(path)
        except struct.error:
            continue  # cut off when the run was stopped
        write_png(path.with_suffix(".png"), width, rows)
        path.unlink()
        if number % step:
            continue
        small = [b"".join(row[x:x + 3] for x in range(0, 3 * width, 9)) for row in rows[::3]]
        if number // step % columns == 0:
            lines.append([b""] * len(small))
        lines[-1] = [a + b for a, b in zip(lines[-1], small)]
    if lines:
        wide = max(len(row) for line in lines for row in line)
        write_png(folder / "sheet.png", wide // 3,
                  [row.ljust(wide, b"\0") for line in lines for row in line])


def append_line(path, line):
    with open(path, "a", encoding="latin-1", newline="\n") as out:
        out.write(line + "\n")


def start(version, folder, options=(), env=(), preset="release", hidden=True, program=None, shots=True):
    """Start the program with its log on stdout, and saves and pictures in `folder`."""
    if not program:
        program = ROOT / "build" / preset / "bin" / "the-found-expedition"
        if sys.platform == "win32":
            program = program.with_suffix(".exe")
    command = [program, "--game", ROOT / "orig" / version, "--user-dir", folder / "user",
               *(["--shots", folder] if shots else []), *options]
    if hidden:
        command += ["--headless", "--mute"]
    # The controller on the desk stays still.
    everything = {**os.environ, "RECOMP_RUMBLE": "0", **{k: str(v) for k, v in dict(env).items()}}
    return subprocess.Popen(list(map(str, command)), cwd=ROOT, env=everything, text=True,
                            encoding="utf-8", errors="replace",
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)


def run(version, args, results):
    folder = ROOT / "build" / "runs" / version
    if folder.exists() and not args.keep:
        shutil.rmtree(folder)
    (folder / "user").mkdir(parents=True, exist_ok=True)

    env = dict(pair.split("=", 1) for pair in args.env)
    options = list(args.arg)
    if args.threads:
        options += ["--dump-threads", args.threads]
    timers = []
    if args.call:
        xbe = Program(ROOT / "orig" / version / "default.xbe")
        calls = folder / "calls.txt"
        calls.write_text("")
        env["FE_CALLS"] = calls
        for call in args.call:
            at, text = call.split(":", 1)
            timers.append(threading.Timer(int(at) / 1000, append_line,
                                          [calls, xbe.encode_call(text)]))

    log = folder / "run.log"
    until = re.compile(args.until) if args.until else None
    started = time.monotonic()
    with open(log, "w", encoding="utf-8", errors="replace") as out:
        process = start(version, folder, options, env, args.preset, not args.window)
        timers.append(threading.Timer(args.seconds, process.kill))
        for timer in timers:
            timer.start()
        matched = False
        for line in process.stdout:
            out.write(line)
            if until and not matched and until.search(line):
                matched = True
                process.kill()
        code = process.wait()
        for timer in timers:
            timer.cancel()
    seconds = time.monotonic() - started
    ending = ("matched --until" if matched else
              "stopped at the time limit" if seconds >= args.seconds else
              f"ended by itself with exit code {code & 0xffffffff:#x}")
    results[version] = (log, f"{ending} after {seconds:.0f} s")
    convert_pictures(folder)


def report(version, log, ending, lines):
    text = log.read_text(encoding="utf-8", errors="replace").splitlines()
    print(f"\n== {version}: {ending}, {len(text)} log lines in {log.relative_to(ROOT)}")
    counts = collections.Counter(re.sub(r"\d+ times?.*|0x0*\d+ ms", "", line.strip())
                                 for line in text if NOTEWORTHY.search(line))
    for line, count in counts.most_common(lines):
        print(f"  {count:5}x {line[:200]}")
    crash = next((i for i, line in enumerate(text) if "[CRASH]" in line), None)
    print("\n".join("  " + line for line in
                    (text[crash:crash + 30] if crash is not None else text[-lines:])))
    frames = sorted(log.parent.glob("shot-*.png"))
    if frames:
        print(f"  {len(frames)} pictures, one a second, overview in "
              f"{(log.parent / 'sheet.png').relative_to(ROOT)}")


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("versions", nargs="+")
    parser.add_argument("--seconds", type=float, default=60)
    parser.add_argument("--until", help="stop at the first log line matching this expression")
    parser.add_argument("--env", action="append", default=[], metavar="NAME=VALUE")
    parser.add_argument("--arg", action="append", default=[], metavar="OPTION",
                        help="passed on to the program")
    parser.add_argument("--call", action="append", default=[], metavar="MS:NAME[:ARGUMENT...]",
                        help="call a script function at that time")
    parser.add_argument("--threads", type=int, default=0, metavar="N")
    parser.add_argument("--preset", default="release")
    parser.add_argument("--window", action="store_true")
    parser.add_argument("--keep", action="store_true", help="keep the saves of the last run")
    parser.add_argument("--lines", type=int, default=15)
    parser.add_argument("--seeds", action="store_true",
                        help="write newly discovered functions to config/<version>.seeds.json")
    args = parser.parse_args()

    # The toolkit's log has characters the Windows console cannot show.
    sys.stdout.reconfigure(errors="replace")
    results = {}
    threads = [threading.Thread(target=run, args=(v, args, results)) for v in args.versions]
    for thread in threads:
        thread.start()
    for thread in threads:
        thread.join()
    for version in args.versions:
        if version not in results:
            print(f"\n== {version}: did not start, is it built?")
            continue
        report(version, *results[version], args.lines)
        if args.seeds:
            work = ROOT / "gen" / version / "analysis"
            subprocess.run([sys.executable, "-m", "tools.seed_from_log", results[version][0],
                            ROOT / "orig" / version / "default.xbe",
                            "--functions", work / "disasm" / "functions.json",
                            "--seeds", ROOT / "config" / f"{version}.seeds.json",
                            "--analysis-json", work / "default_analysis.json"],
                           cwd=ROOT / "xboxrecomp")


if __name__ == "__main__":
    sys.exit(main())
