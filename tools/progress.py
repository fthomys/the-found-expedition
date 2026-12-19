"""Live lines for steps that take minutes, as recompile.py shows them.

    with Board() as board:
        board.step("usa", "2/5 Disassembly", log=path, usual=225)
        board.finished("usa", "Disassembly")
        board.done("usa", "up to date")

In a terminal every name has a line with a spinner, the time and what the log
says last. Anywhere else, such as in a pipe, only finished steps are printed.
"""

import re
import shutil
import sys
import threading
import time

SPINNER = "|/-\\"
# "Phase 5: Detecting functions...", "Translating 34220 functions..."
ACTIVITY = re.compile(r"^(?:Phase \d+: )?([A-Z][a-z][^.:\\/]*?)(?: to .*)?\.\.\.$")
PERCENT = re.compile(r"(\d+)%$")


def clock(seconds):
    return f"{int(seconds) // 60}:{int(seconds) % 60:02}"


def understands_escapes():
    if not sys.stdout.isatty():
        return False
    if sys.platform != "win32":
        return True
    import ctypes
    kernel, mode = ctypes.windll.kernel32, ctypes.c_ulong()
    console = kernel.GetStdHandle(-11)
    return bool(kernel.GetConsoleMode(console, ctypes.byref(mode))
                and kernel.SetConsoleMode(console, mode.value | 4))


class Step:
    def __init__(self, title, log, usual):
        self.title, self.log, self.usual = title, log, usual
        self.started = time.monotonic()
        self.place = log.stat().st_size if log and log.exists() else 0
        self.activity, self.percent, self.rest = "", "", ""

    def seconds(self):
        return time.monotonic() - self.started

    def read_log(self):
        if not self.log or not self.log.exists():
            return
        with open(self.log, "rb") as log:
            log.seek(self.place)
            new = log.read()
        self.place += len(new)
        *lines, self.rest = re.split(r"[\r\n]", self.rest + new.decode("utf-8", "replace"))
        for line in [*lines, self.rest]:
            line = line.strip()
            if found := ACTIVITY.match(line):
                self.activity, self.percent = found[1][0].lower() + found[1][1:], ""
            elif found := PERCENT.search(line):
                self.percent = f" {found[1]} %"

    def line(self, name, spinner):
        spent = clock(self.seconds())
        if self.usual and self.usual > 10:
            spent += f" of about {clock(self.usual)}"
        return f"{spinner} {name:8} {self.title:24} {spent:21} {self.activity}{self.percent}"


class Board:
    def __init__(self):
        self.live = understands_escapes()
        self.steps, self.drawn, self.turn = {}, 0, 0
        self.lock, self.stop = threading.Lock(), threading.Event()
        self.thread = threading.Thread(target=self.animate, daemon=True)

    def __enter__(self):
        if self.live:
            self.thread.start()
        return self

    def __exit__(self, *error):
        self.stop.set()
        if self.live:
            self.thread.join()
            with self.lock:
                self.steps.clear()
                self.draw()

    def step(self, name, title, log=None, usual=None):
        """Show a new step for this name in place of the last one."""
        with self.lock:
            self.steps[name] = Step(title, log, usual)

    def finished(self, name, title):
        """End the step and return how long it took."""
        with self.lock:
            seconds = self.steps.pop(name).seconds()
            if not self.live:
                print(f"{name}: {title} {seconds:.0f} s", flush=True)
        return seconds

    def done(self, name, text):
        with self.lock:
            self.steps.pop(name, None)
            self.draw(f"{name}: {text}")

    def animate(self):
        while not self.stop.wait(0.12):
            with self.lock:
                for step in self.steps.values():
                    step.read_log()
                self.turn += 1
                self.draw()

    def draw(self, above=None):
        """Print a line that stays, then the live lines again below it."""
        if not self.live:
            if above:
                print(above, flush=True)
            return
        width = shutil.get_terminal_size().columns - 1
        spinner = SPINNER[self.turn % len(SPINNER)]
        lines = [step.line(name, spinner)[:width] for name, step in self.steps.items()]
        up = f"\x1b[{self.drawn}A" if self.drawn else ""
        shown = ([above] if above else []) + lines
        sys.stdout.write(up + "\r" + "".join(f"{line}\x1b[K\n" for line in shown) + "\x1b[J")
        sys.stdout.flush()
        self.drawn = len(lines)
