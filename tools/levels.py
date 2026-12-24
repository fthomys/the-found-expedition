"""Visit the levels one after another and report what goes wrong in them.

    python tools/levels.py usa                       all 90, four programs at once
    python tools/levels.py germany a05 b01           only these
    python tools/levels.py usa --play 30 --jobs 2    half a minute in each, two at once
    python tools/levels.py usa a05 --jobs 1 --arg=--render-scale --arg=4
                                                     with options of the program; one at a
                                                     time for a frame rate that means something

Each program loads one level after the other and presses buttons for a while.
After a fault a new program goes on with the next level.
build/runs/levels-<version>/ holds a picture and the log of every level, and
sheet.png with six pictures a row in the order of the report.
"""

import argparse
import queue
import re
import shutil
import sys
import threading
import time
from pathlib import Path

from resource_names import find_names, name_hash, read_index
from run import NOTEWORTHY, append_line, read_bmp, start, take_version, write_png
from script_functions import Program

ROOT = Path(__file__).resolve().parent.parent
TROUBLE = re.compile(NOTEWORTHY.pattern + r"|not supported", re.IGNORECASE)
# In every run, and known: docs/roadmap.md and the GPU's own summary.
USUAL = re.compile(r"`(cli|sti)`|unhandled methods")
FAULT = re.compile(r"\[(ICALL|CRASH)\]")
ANSWER = re.compile(r"\[SCRIPT\] ([0-9A-F]{8}) with \d+ arguments, result ([0-9A-F]{8})")
PEEK = re.compile(r"\[SCRIPT\] peek ([0-9A-F]{8}): ([0-9A-F]{8})")
FRAMES = re.compile(r"\[GPU\] ([0-9.]+) fps")
# Run ahead, jump, strike, look around: enough to move the world.
MOVES = ["lup:1500", "a", "x", "lup+a:700", "lright:900", "b", "rright:700", "lup:1500", "x"]


class Session:
    """One running program that is sent from level to level."""

    def __init__(self, version, folder, xbe, options=(), env=(), program=None, **how):
        self.folder = folder
        shutil.rmtree(folder, ignore_errors=True)
        (folder / "user").mkdir(parents=True)
        self.calls, self.pad = folder / "calls.txt", folder / "pad.txt"
        self.calls.write_text("")
        self.pad.write_text("")
        self.codes = {name: xbe.encode_call(name) for name in ("GetCurLevel", "GetHarryPointer", "IsHarryDying")}
        self.load_level = xbe.encode_call("LoadLevel:x").split(":")[0]
        self.lines, self.answers, self.answered = [], {}, threading.Condition()
        self.process = start(version, folder, options,
                             {"FE_CALLS": self.calls, "RECOMP_PAD_LIVE": self.pad, **dict(env)},
                             program=program, **how)
        self.reader = threading.Thread(target=self.read, daemon=True)
        self.reader.start()

    def read(self):
        with open(self.folder / "run.log", "w", encoding="utf-8") as log:
            for line in self.process.stdout:
                log.write(line)
                if m := ANSWER.search(line):
                    with self.answered:
                        count, _ = self.answers.get(m[1], (0, 0))
                        self.answers[m[1]] = count + 1, int(m[2], 16)
                        self.answered.notify_all()
                else:
                    self.lines.append(line.rstrip())

    def ask(self, name, seconds=10):
        """Make one of the calls in `codes` and return what it answers."""
        call = self.codes[name]
        code = call.split(":")[0]
        with self.answered:
            before, _ = self.answers.get(code, (0, 0))
            append_line(self.calls, call)
            if self.answered.wait_for(lambda: self.answers.get(code, (0, 0))[0] > before, seconds):
                return self.answers[code][1]
        return None

    def peek(self, addresses, seconds=3):
        """The words at these addresses, or None. A line torn by another thread's is asked for again."""
        found, end = {}, time.monotonic() + seconds
        while time.monotonic() < end and self.running():
            first, again = len(self.lines), time.monotonic() + 0.5
            append_line(self.calls, "\n".join(f"peek {a:08X}" for a in addresses if a not in found))
            while time.monotonic() < again:
                time.sleep(0.02)
                for line in self.lines[first:]:
                    if m := PEEK.search(line):
                        found[int(m[1], 16)] = int(m[2], 16)
                if all(a in found for a in addresses):
                    return [found[a] for a in addresses]
        return None

    def running(self):
        return self.process.poll() is None

    def wait_for(self, name, ready, seconds, buttons=()):
        """Ask the game twice a second until `ready` likes the answer."""
        end = time.monotonic() + seconds
        step = 0
        while time.monotonic() < end and self.running():
            answer = self.ask(name, 2)
            if answer is not None and ready(answer):
                return True
            if buttons and step % 4 == 0:
                append_line(self.pad, buttons[step // 4 % len(buttons)])
            step += 1
            time.sleep(0.5)
        return False

    def begin_game(self):
        """LoadLevel does nothing before a game runs: past the films to New Game."""
        if not self.wait_for("GetCurLevel", lambda level: level != 0, 120, buttons=["start", "a"]):
            return False
        # A level loaded during the fade leaves the screen black, and no script function tells its end.
        time.sleep(10)
        return True

    def load(self, value):
        # IsHarryDying needs him, and while he dies LoadLevel follows a null pointer: there is no camera.
        self.wait_for("GetHarryPointer", lambda harry: harry != 0, 30)
        self.wait_for("IsHarryDying", lambda dying: not dying, 20)
        append_line(self.calls, f"{self.load_level}:{value:08X}")
        return self.wait_for("GetCurLevel", lambda level: level == value, 60)

    def play(self, seconds):
        end = time.monotonic() + seconds
        step = 0
        while time.monotonic() < end and self.running():
            append_line(self.pad, MOVES[step % len(MOVES)])
            step += 1
            time.sleep(min(1.6, seconds))

    def picture(self):
        for path in reversed(sorted(self.folder.glob("shot-*.bmp"))):
            try:
                return read_bmp(path)
            except Exception:
                continue  # still being written
        return 640, [bytes(1920)] * 480

    def close(self):
        if self.running():
            self.process.kill()
        self.process.wait()
        self.reader.join()


def brightness(rows):
    """Mean of some of the pixels, 0 to 255."""
    samples = [value for row in rows[::7] for value in row[::97]]
    return sum(samples) / len(samples)


def visit(session, value, seconds):
    """Load and play one level: what happened, and the log lines of it."""
    first = len(session.lines)
    if not session.load(value):
        outcome = "does not load" if session.running() else "crashes while loading"
    else:
        session.play(seconds)
        if session.ask("GetCurLevel") is None:
            outcome = "hangs" if session.running() else "crashes"
        else:
            outcome = "ok"
    if not session.running():
        session.reader.join()
    lines = session.lines[first:]
    if outcome == "ok" and any(FAULT.search(line) for line in lines):
        outcome = "goes on after a fault"
    return outcome, lines


def work(number, version, levels, args, xbe, names, results):
    folder = ROOT / "build" / "runs" / f"levels-{version}"
    session, failed_starts = None, 0
    while failed_starts < 3:
        try:
            value = levels.get_nowait()
        except queue.Empty:
            break
        if session is None:
            # The log of a start that failed stays.
            again = f"-{failed_starts}" if failed_starts else ""
            session = Session(version, folder / f"program-{number}{again}", xbe, args.arg)
            if not session.begin_game():
                print(f"program {number} never reached a level", flush=True)
                session.close()
                session = None
                failed_starts += 1
                levels.put(value)
                continue
        outcome, lines = visit(session, value, args.play)
        name = names.get(value, f"{value:08X}")
        (folder / f"{name}.log").write_text("\n".join(lines), encoding="utf-8")
        width, rows = session.picture()
        write_png(folder / f"{name}.png", width, rows)
        results[value] = outcome, lines, rows
        print(f"{name:20} {outcome}", flush=True)
        if outcome != "ok":
            session.close()
            session = None
    if session:
        session.close()


def report(wanted, names, results, folder):
    first_seen = {}
    for value in wanted:
        outcome, lines, rows = results.get(value, ("not visited", [], None))
        rates = [float(m[1]) for line in lines if (m := FRAMES.search(line))]
        slowest = f"{min(rates):.0f} fps" if rates else ""
        dark = "dark picture" if rows and brightness(rows) < 3 else ""
        print(f"{names.get(value, f'{value:08X}'):20} {outcome:22} {slowest:8} {dark}".rstrip())
        for line in lines:
            if TROUBLE.search(line) and not USUAL.search(line):
                text = re.sub(r"\d+ times?.*", "", line.strip())
                first_seen.setdefault(text, []).append(names.get(value, f"{value:08X}"))
    print("\nIn the log, with the levels it came up in:")
    for text, where in first_seen.items():
        places = list(dict.fromkeys(where))
        print(f"  {text[:150]}\n      {' '.join(places[:12])}{' ...' if len(places) > 12 else ''}")

    shown = [results[value][2] for value in wanted if value in results]
    lines = []
    for at in range(0, len(shown), 6):
        small = [[b"".join(row[x:x + 3] for x in range(0, len(row), 9)) for row in rows[::3]]
                 for rows in shown[at:at + 6]]
        lines += [b"".join(row).ljust(6 * 642, b"\0") for row in zip(*small)]
    if lines:
        write_png(folder / "sheet.png", len(lines[0]) // 3, lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("levels", nargs="*", metavar="[VERSION] LEVEL",
                        help="names or hashes (default: all); the version played when none is named")
    parser.add_argument("--play", type=float, default=12, help="seconds in each level")
    parser.add_argument("--jobs", type=int, default=4, help="programs at once")
    parser.add_argument("--arg", action="append", default=[], metavar="OPTION",
                        help="passed on to the program")
    args = parser.parse_args()
    args.version, args.levels = take_version(args.levels)

    disc = ROOT / "orig" / args.version
    known = read_index(disc / "index.ind")["Levels"]
    names = find_names(disc, known)
    wanted = sorted(known, key=lambda value: names.get(value, f"~{value:08X}"))
    if args.levels:
        wanted = [value if (value := name_hash(text)) in known else int(text, 16)
                  for text in args.levels]
    folder = ROOT / "build" / "runs" / f"levels-{args.version}"
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir(parents=True)

    levels = queue.Queue()
    for value in wanted:
        levels.put(value)
    xbe, results = Program(disc / "default.xbe"), {}
    workers = [threading.Thread(target=work,
                                args=(number, args.version, levels, args, xbe, names, results))
               for number in range(min(args.jobs, len(wanted)))]
    for worker in workers:
        worker.start()
    for worker in workers:
        worker.join()
    print()
    report(wanted, names, results, folder)


if __name__ == "__main__":
    sys.exit(main())
