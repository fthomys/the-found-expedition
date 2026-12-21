"""How long new shaders stop the game, and how long making them ahead takes.

    python tools/first_start.py                            the first start, with shaders new to the driver
    python tools/first_start.py --gpu direct3d12
    python tools/first_start.py usa --ahead build/runs/levels-usa
                                   every shaders.bin of a tools/levels.py run together, made ahead

FE_GPU_FRESH makes every shader new to the driver, with Vulkan and on a Mac; Direct3D 12
compiles each of them anew anyway. A start goes to the first level and fights for 20
seconds, and the frames that made shaders or pipelines are listed. Nothing else may run
while it measures, another copy of the game included.
"""

import argparse
import shutil
import struct
import sys
import time
from pathlib import Path

from levels import Session
from run import ROOT, append_line, start, version_here
from script_functions import VERSIONS, Program
from slow_frames import MOVES, PART, SLOW

FOLDER = ROOT / "build" / "runs" / "first-start"


def together(folder):
    """The records of every program-*/user/shaders.bin below `folder`, each once."""
    header, records = None, {}
    for path in sorted(Path(folder).glob("program-*/user/shaders.bin")):
        data = path.read_bytes()
        header, at = data[:16], 16
        while at + 8 <= len(data):
            kind, size = struct.unpack_from("<II", data, at)
            records.setdefault(data[at:at + 8 + size], kind)
            at += 8 + size
    if not header:
        sys.exit(f"no shaders.bin below {folder}")
    # Shaders before pipelines, as the file is read.
    return header + b"".join(sorted(records, key=records.get))


def ahead(version, gpu, fresh, data):
    shutil.rmtree(FOLDER, ignore_errors=True)
    (FOLDER / "user").mkdir(parents=True)
    (FOLDER / "user" / "shaders.bin").write_bytes(data)
    process = start(version, FOLDER, ["--gpu", gpu], {"FE_GPU_FRESH": fresh} if fresh else {}, shots=False)
    end, said = time.monotonic() + 90, "no answer in 90 s"
    for line in process.stdout:
        if "made ahead" in line:
            said = line.strip()
            break
        if time.monotonic() > end:
            break
    process.kill()
    process.wait()
    print(f"{gpu:11} {'new' if fresh else 'known':6} {said}", flush=True)


def first_level(version, gpu, fresh):
    environment = {"FE_SLOW_FRAMES": 18, "FE_HIDE_WINDOW": "1"} | ({"FE_GPU_FRESH": fresh} if fresh else {})
    session = Session(version, FOLDER, Program(ROOT / "orig" / version / "default.xbe"),
                      ["--mute", "--gpu", gpu], environment, hidden=False, shots=False)
    try:
        if not session.wait_for("GetCurLevel", lambda level: level != 0, 120, buttons=["start", "a"]):
            sys.exit(f"never reached a level, see {FOLDER}")
        for step in range(12):
            append_line(session.pad, MOVES[step % len(MOVES)])
            time.sleep(1.6)
    finally:
        session.close()
    frames = [(float(m[3]), float(m[2]), {name: (int(count), float(spent)) for count, name, spent in PART.findall(m[4])})
              for line in session.lines if (m := SLOW.search(line))]
    made = [f for f in frames if f[2]["shaders"][0] or f[2]["pipelines"][0]]
    print(f"{gpu:11} {'new' if fresh else 'known':6} {len(made)} slow frames made something: shaders "
          f"{sum(f[2]['shaders'][1] for f in made):.0f} ms, pipelines {sum(f[2]['pipelines'][1] for f in made):.0f} ms")
    for took, at, parts in sorted(made, key=lambda f: -f[0])[:5]:
        print(f"{'':19}{took:7.1f} ms at {at:6.1f} s: "
              + ", ".join(f"{count} {name} {spent:.1f}" for name, (count, spent) in parts.items() if count), flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("version", nargs="?", choices=VERSIONS, help="the one played when left out")
    parser.add_argument("--gpu", default="vulkan", choices=("vulkan", "direct3d12", "metal"))
    parser.add_argument("--ahead", type=Path, metavar="FOLDER", help="of a tools/levels.py run")
    parser.add_argument("--times", type=int, default=2)
    args = parser.parse_args()
    args.version = args.version or version_here()

    word = f"w{int(time.time())}"
    if args.ahead:
        data = together(args.ahead)
        print(f"{len(data)} bytes of shaders and pipelines")
        for i in range(args.times):
            ahead(args.version, args.gpu, f"{word}{i}", data)
        ahead(args.version, args.gpu, None, data)
        return
    for i in range(args.times):
        first_level(args.version, args.gpu, f"{word}{i}")


if __name__ == "__main__":
    main()
