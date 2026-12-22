"""Check that films run evenly at every frame rate.

    python tools/films.py                       the film behind the title, on the disc played last
    python tools/films.py usa --rates 0 144     at the disc's own rate, then at 144
    python tools/films.py germany --start       the logos and the film before the title

Each run writes down when a film had its next picture (FE_FRAME_TIMES, the lines `f`). A film
is uneven when a picture stays much longer than most, which is an error. Rates run one after
the other, in build/runs/films-<version>/.
"""

import argparse
import re
import shutil
import statistics
import sys
import time

from run import ROOT, start, take_version

PICTURE = re.compile(r"^f ([\d.]+) ", re.MULTILINE)


def measure(version, rate, seconds, options):
    folder = ROOT / "build" / "runs" / f"films-{version}" / str(rate)
    shutil.rmtree(folder, ignore_errors=True)
    (folder / "user").mkdir(parents=True)
    times = folder / "frames.txt"
    with open(folder / "run.log", "w", encoding="utf-8") as log:
        process = start(version, folder, ["--frame-rate", rate, *options], {"FE_FRAME_TIMES": times}, shots=False)
        limit = time.monotonic() + seconds
        for line in process.stdout:
            log.write(line)
            if time.monotonic() > limit:
                break
        process.kill()
        process.wait()
    return [float(at) for at in PICTURE.findall(times.read_text() if times.is_file() else "")]


def report(rate, pictures):
    """The runs of pictures without a break of a second, which is between two films."""
    films, last = [[]], None
    for at in pictures:
        if last is not None and at - last > 1000:
            films.append([])
        films[-1].append(at)
        last = at
    even = True
    for film in films:
        gaps = [b - a for a, b in zip(film, film[1:])]
        if len(gaps) < 75:
            continue
        # The first pictures come while the game still loads.
        gaps = gaps[25:]
        usual = statistics.median(gaps)
        # A picture that is the same as the one before counts as one that stays, so two do no harm.
        late = [gap for gap in gaps if gap > 2.5 * usual]
        good = 20 < usual < 60 and len(late) <= len(gaps) // 100
        even &= good
        print(f"{rate or 'disc':>6}{1000 * len(gaps) / sum(gaps):12.1f}{min(gaps):10.1f}{usual:8.1f}{max(gaps):8.1f}"
              f"{len(late):7} of {len(gaps):<5} {'even' if good else 'UNEVEN'}", flush=True)
    if not any(len(film) > 75 for film in films):
        print(f"{rate or 'disc':>6}  no film was seen")
        even = False
    return even


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("version", nargs="*")
    parser.add_argument("--rates", type=int, nargs="+", default=[0, 60, 120, 1000])
    parser.add_argument("--seconds", type=float, help="of each run (14, with --start 45)")
    parser.add_argument("--start", action="store_true", help="the films before the title")
    args = parser.parse_args()
    version, _ = take_version(args.version)
    options = ["--quick-start", "0" if args.start else "1"]
    print(f"{'rate':>6}{'pictures/s':>12}{'gap least':>10}{'median':>8}{'most':>8}{'late':>7}")
    seconds = args.seconds or (45 if args.start else 14)
    results = [report(rate, measure(version, rate, seconds, options)) for rate in args.rates]
    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main())
