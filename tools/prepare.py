"""From a disc image to a game that can be started, as the launcher runs it.

    python tools/prepare.py path/to.iso              into this checkout
    python tools/prepare.py path/to.iso --home DIR   into DIR/orig and DIR/gen
    python tools/prepare.py --again usa --home DIR   a disc that is unpacked already

Prints a line for the launcher whenever something changes:

    @disc usa                which disc it is
    @step disasm             read, unpack, the stages of recompile.py, compile
    @progress 0.412 95       how much of everything is done, and the seconds left
    @done usa
    @error unknown-disc ...  no-file, not-a-disc, unknown-disc, no-space or failed, and the details

With --watch it ends, and all it started, once its standard input closes: so nothing
goes on when the launcher is closed or crashes.
"""

import argparse
import os
import platform
import shutil
import signal
import subprocess
import sys
import threading
import time
import traceback
from pathlib import Path

# Seconds on the computer it was measured on, only to share out the bar; how fast this
# one is shows after the first steps.
USUAL = {"read": 3, "unpack": 2, "parse": 1, "disasm": 163, "func_id": 6, "abi": 4, "recomp": 99,
         "arrange": 4, "compile": 40}
# The unpacked disc, the translation and the compiled code take 1.5 GB.
SPACE_NEEDED = 2 << 30


def say(kind, *words):
    print(f"@{kind}", *words, flush=True)


class Progress:
    """Stands in for progress.Board, whose calls recompile.py makes."""

    def __init__(self, steps):
        self.steps, self.number, self.part = steps, -1, None
        self.started, self.spent, self.expected = time.monotonic(), 0.0, 0.0
        self.lock, self.stop = threading.Lock(), threading.Event()
        threading.Thread(target=self.repeat, daemon=True).start()

    def begin(self, step, part=None):
        """`part` returns how much of the step is done, where that can be known."""
        with self.lock:
            self.number, self.part, self.started = self.steps.index(step), part, time.monotonic()
        say("step", step)

    def end(self):
        with self.lock:
            seconds = time.monotonic() - self.started
            self.spent += seconds
            self.expected += USUAL[self.steps[self.number]]
            print(f"{self.steps[self.number]} took {seconds:.0f} s", flush=True)
        return seconds

    def repeat(self):
        while not self.stop.wait(0.5):
            with self.lock:
                if self.number < 0:
                    continue
                usual = USUAL[self.steps[self.number]]
                before = sum(USUAL[step] for step in self.steps[:self.number])
                # Short steps say little about the speed of this computer.
                pace = self.spent / self.expected if self.expected > 30 else 1.0
                seconds = time.monotonic() - self.started
                # A step that takes longer than expected comes closer to its end and never gets there.
                done = self.part() if self.part else 1 - 2 ** (-1.6 * seconds / (usual * pace))
                done = min(max(done, 0.0), 0.99)
                total = sum(USUAL[step] for step in self.steps)
                left = (total - before - usual * done) * pace
            say("progress", f"{(before + usual * done) / total:.3f}", round(left))

    def step(self, _, title, log=None, usual=None):
        from recompile import STAGES, TITLES
        self.begin(STAGES[TITLES.index(title.split(" ", 1)[1])])

    def finished(self, *_):
        return self.end()

    def done(self, *_):
        pass


class Failure(Exception):
    def __init__(self, kind, text):
        super().__init__(text)
        self.kind = kind


def take_input():
    """Keep the standard input to ourselves. A program that inherits it hangs at its start on
    Windows as long as someone reads from it."""
    ours = os.dup(0)
    nothing = os.open(os.devnull, os.O_RDONLY)
    os.dup2(nothing, 0)
    os.close(nothing)
    return ours


def end_with_parent(watched):
    """Wait for the end of that input, then end this process and its children."""
    while os.read(watched, 1):
        pass
    if sys.platform == "win32":
        subprocess.run(["taskkill", "/T", "/F", "/PID", str(os.getpid())], capture_output=True,
                       creationflags=subprocess.CREATE_NO_WINDOW)
    else:
        os.killpg(os.getpgrp(), signal.SIGKILL)


def folder_size(folder):
    return sum(path.stat().st_size for path in folder.rglob("*") if path.is_file())


def readable(image):
    """Whether the image can be read from now. A network drive can be gone at any time."""
    try:
        with open(image, "rb") as file:
            return bool(file.read(1))
    except OSError:
        return False


def unpack(image, progress):
    import recompile

    configs = recompile.load_configs()
    progress.begin("read")
    # The toolkit's programs run in a folder of their own.
    image = Path(image).resolve()
    if not readable(image):
        raise Failure("no-file", f"cannot read {image}")
    recompile.ORIG.mkdir(parents=True, exist_ok=True)
    recompile.GEN.mkdir(parents=True, exist_ok=True)
    # What is left when the last time was cut short.
    for folder in recompile.ORIG.glob(".*-*"):
        shutil.rmtree(folder, ignore_errors=True)
    try:
        version = recompile.recognise(image, configs)
    except recompile.UnknownDisc as error:
        raise Failure("unknown-disc", str(error))
    except RuntimeError as error:
        raise Failure("not-a-disc" if readable(image) else "no-file", str(error))
    progress.end()
    say("disc", version)
    if not (recompile.ORIG / version / "default.xbe").exists():
        if shutil.disk_usage(recompile.ORIG).free < SPACE_NEEDED:
            raise Failure("no-space", str(SPACE_NEEDED >> 30))
        size, partial = image.stat().st_size, recompile.partial_folder(version)
        progress.begin("unpack", lambda: folder_size(partial) / size)
        try:
            recompile.unpack(image, version)
        except RuntimeError as error:
            raise Failure("failed" if readable(image) else "no-file", str(error))
        progress.end()
    return version


def prepare(args, progress):
    import library
    import recompile

    print(f"Python {platform.python_version()} at {sys.executable}, {platform.platform()}")
    print(f"translator {recompile.ROOT}, discs in {recompile.HOME}, "
          f"{shutil.disk_usage(recompile.HOME).free >> 30} GB free")
    # Looked for now, not after four minutes.
    print(f"compiler {library.find_clang()}", flush=True)
    version = args.again or unpack(args.image, progress)
    if args.again:
        # Asked for because it does not work: not even a library that looks up to date stays.
        library.library_path(version).unlink(missing_ok=True)
    recompile.recompile(version, None, progress)
    counts = [0, 1]
    progress.begin("compile", lambda: counts[0] / counts[1])
    library.build(version, report=lambda done, total: counts.__setitem__(slice(None), (done, total)))
    progress.end()
    return version


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("image", nargs="?", help="the disc image")
    parser.add_argument("--again", choices=("germany", "europe", "usa"), metavar="VERSION")
    parser.add_argument("--home", help="where discs and translated code go")
    parser.add_argument("--watch", action="store_true", help="end when standard input closes")
    args = parser.parse_args()
    if bool(args.image) == bool(args.again):
        parser.error("name a disc image, or a version with --again")
    if args.home:
        os.environ["FE_HOME"] = str(Path(args.home).resolve())
    if args.watch:
        if sys.platform != "win32" and os.getpid() != os.getpgrp():
            os.setpgrp()
        threading.Thread(target=end_with_parent, args=(take_input(),), daemon=True).start()

    steps = list(USUAL) if args.image else [step for step in USUAL if step not in ("read", "unpack")]
    progress = Progress(steps)
    try:
        version = prepare(args, progress)
    except Failure as error:
        say("error", error.kind, " ".join(str(error).split()))
        return 1
    except (RuntimeError, OSError, SystemExit) as error:
        # The whole text goes to the log; a line has to hold the launcher's message.
        traceback.print_exc()
        say("error", "failed", " ".join(str(error).split())[:600])
        return 1
    finally:
        progress.stop.set()
    say("done", version)
    return 0


if __name__ == "__main__":
    # Not sys.exit: a thread may still wait for the standard input.
    try:
        code = main()
    except Exception:
        traceback.print_exc()
        say("error", "failed", "unexpected, see the log")
        code = 1
    sys.stdout.flush()
    os._exit(code)
