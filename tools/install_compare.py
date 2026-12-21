"""Install packages as a player would and prepare every disc with each, to compare them.

    python tools/install_compare.py OLD.zip NEW.zip      both, disc by disc
    python tools/install_compare.py NEW.zip              one alone: its times and checks

Each zip is unpacked into build/install-compare/<name>/installed, and its translator
prepares every image in orig/ as the launcher has it done, into a folder of its own, one
disc after the other. Nothing else may run meanwhile. On Windows it runs as the launcher
starts it, without a console, on a desktop nobody sees, where any window that opens is
an error. Then come the sizes, the time of each step, the C code and the objects side by
side, and whether the game runs for 20 seconds with each library. A package from before
recomp prepare runs its tools/prepare.py with the Python it brings.
"""

import argparse
import ctypes
import hashlib
import os
import re
import shutil
import subprocess
import sys
import time
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "build" / "install-compare"
WINDOWS = sys.platform == "win32"
EXE = ".exe" if WINDOWS else ""
GAME_SECONDS = 20


def folder_size(folder):
    return sum(path.stat().st_size for path in folder.rglob("*") if path.is_file())


def checksums(folder):
    return {path.name: hashlib.sha256(path.read_bytes()).hexdigest() for path in sorted(folder.glob("*"))
            if path.is_file()}


def install(archive, name):
    folder = OUT / name
    shutil.rmtree(folder, ignore_errors=True)
    with zipfile.ZipFile(archive) as packed:
        packed.extractall(folder / "installed")
    program = next((folder / "installed").rglob(f"the-found-expedition{EXE}"))
    if not WINDOWS:
        for path in (folder / "installed").rglob("*"):
            if path.is_file() and (path.parent.name == "bin" or path == program):
                path.chmod(0o755)
    return folder, program


def prepare_command(program, image, home):
    translator = program.parent / "translator"
    if (translator / "tools" / "prepare.py").exists():
        python = translator / "python" / ("python.exe" if WINDOWS else "bin/python3")
        return [python, "-X", "utf8", "-B", "-s", translator / "tools" / "prepare.py", image, "--home", home, "--watch"]
    return [translator / "bin" / f"recomp{EXE}", "prepare", image, "--home", home, "--watch"]


class Hidden:
    """A program started as the launcher starts the translator: without a console, its
    input a pipe that stays open, its output in a file. On Windows on a desktop of its own."""

    def __init__(self, command, log, name):
        self.log, self.windows_seen = log, set()
        self.output = open(log, "wb")
        if not WINDOWS:
            self.process = subprocess.Popen(list(map(str, command)), stdin=subprocess.PIPE, stdout=self.output,
                                            stderr=subprocess.STDOUT)
            return
        import installer_test as hidden
        from ctypes import wintypes
        import msvcrt
        self.hidden, self.user32 = hidden, hidden.user32
        self.desktop = hidden.user32.CreateDesktopW(f"{hidden.DESKTOP}-{name}", None, None, 0, 0x10000000, None)
        if not self.desktop:
            raise ctypes.WinError(ctypes.get_last_error())
        read, self.write = os.pipe()
        handles = [msvcrt.get_osfhandle(read), msvcrt.get_osfhandle(self.output.fileno())]
        for handle in handles:
            os.set_handle_inheritable(handle, True)
        start, self.info = hidden.StartupInfo(desktop=f"{hidden.DESKTOP}-{name}"), hidden.ProcessInfo()
        start.cb = ctypes.sizeof(start)
        start.numbers[7] = 0x100                                    # STARTF_USESTDHANDLES
        start.handles[0], start.handles[1], start.handles[2] = handles[0], handles[1], handles[1]
        line = subprocess.list2cmdline(map(str, command))
        # CREATE_NO_WINDOW, as SDL starts a program in the background.
        if not hidden.kernel32.CreateProcessW(None, ctypes.create_unicode_buffer(line), None, None, True,
                                              0x08000000, None, None, ctypes.byref(start), ctypes.byref(self.info)):
            raise ctypes.WinError(ctypes.get_last_error())
        os.close(read)
        self.code = wintypes.DWORD()

    def look(self):
        if not WINDOWS:
            return
        found = []
        self.user32.EnumDesktopWindows(self.desktop, self.hidden.EACH(lambda one, _: found.append(one) or True), 0)
        for one in found:
            if self.user32.IsWindowVisible(one):
                self.windows_seen.add(self.hidden.words(one, self.user32.GetClassNameW) or "a window")

    def running(self):
        self.look()
        if not WINDOWS:
            return self.process.poll() is None
        return self.hidden.kernel32.WaitForSingleObject(self.info.process, 0) != 0

    def wait(self, limit):
        end = time.monotonic() + limit
        while self.running():
            if time.monotonic() > end:
                return False
            time.sleep(0.1)
        return True

    def stop(self):
        """Close its input, then end what is left of it."""
        if WINDOWS:
            os.close(self.write)
            if not self.wait(5):
                subprocess.run(["taskkill", "/T", "/F", "/PID", str(self.info.pid)], capture_output=True)
            self.hidden.kernel32.GetExitCodeProcess(self.info.process, ctypes.byref(self.code))
            self.hidden.kernel32.CloseHandle(self.info.thread)
            self.hidden.kernel32.CloseHandle(self.info.process)
            code = self.code.value
        else:
            self.process.stdin.close()
            try:
                self.process.wait(5)
            except subprocess.TimeoutExpired:
                self.process.kill()
            code = self.process.wait()
        self.output.close()
        return code


def prepare(folder, program, image, index):
    home, log = folder / "home", folder / f"prepare-{index}.log"
    # The launcher makes it before it starts the translator.
    home.mkdir(parents=True, exist_ok=True)
    began = time.monotonic()
    run = Hidden(prepare_command(program, image, home), log, f"{folder.name}-{index}")
    finished = run.wait(900)
    seconds = time.monotonic() - began
    run.stop()
    text = log.read_text(encoding="utf-8", errors="replace")
    steps = {step: int(took) for step, took in re.findall(r"^(\w+) took (\d+) s", text, re.M)}
    version = next(iter(re.findall(r"^@done (\w+)", text, re.M)), None)
    error = next(iter(re.findall(r"^@error (.*)", text, re.M)), None)
    if not finished:
        error = error or "still running after 15 minutes"
    return {"version": version, "seconds": seconds, "steps": steps, "error": error, "windows": run.windows_seen}


def play(folder, program, version):
    home, log = folder / "home", folder / f"game-{version}.log"
    user = folder / f"user-{version}"
    shutil.rmtree(user, ignore_errors=True)
    command = [program, "--game", home / "orig" / version, "--library", home / "gen" / version / f"game{library_suffix()}",
               "--user-dir", user, "--headless", "--mute"]
    run = Hidden(command, log, f"{folder.name}-game-{version}")
    ended = run.wait(GAME_SECONDS)
    run.stop()
    text = log.read_text(encoding="utf-8", errors="replace")
    if ended:
        return f"ended after less than {GAME_SECONDS} s"
    if "[CRASH]" in text:
        return "crashed"
    return f"ran {GAME_SECONDS} s, {len(text.splitlines())} log lines" + (f", windows: {', '.join(run.windows_seen)}"
                                                                         if run.windows_seen else "")


def differ(names):
    if not names:
        return "all the same"
    return f"{len(names)} differ: {', '.join(names[:5])}{', ...' if len(names) > 5 else ''}"


def library_suffix():
    return {"win32": ".dll", "darwin": ".dylib"}.get(sys.platform, ".so")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("packages", nargs="+", type=Path, help="zips made by tools/package.py")
    args = parser.parse_args()
    images = sorted((ROOT / "orig").glob("*.iso"))
    if not images:
        raise SystemExit("no disc image in orig/")
    names = [chr(ord("a") + i) for i in range(len(args.packages))]
    installed = {name: install(archive, name) for name, archive in zip(names, args.packages)}
    lines = ["| | " + " | ".join(f"{name}: {archive.name}" for name, archive in zip(names, args.packages)) + " |",
             "|---|" + "---|" * len(names),
             "| zip | " + " | ".join(f"{archive.stat().st_size / 1e6:.1f} MB" for archive in args.packages) + " |",
             "| installed | " + " | ".join(f"{folder_size(installed[n][0] / 'installed') / 1e6:.1f} MB" for n in names) + " |"]
    results = {name: {} for name in names}
    for index, image in enumerate(images):
        # Each in turn comes first, so that the disc's cache helps both alike.
        order = names[index % len(names):] + names[:index % len(names)]
        for name in order:
            result = prepare(*installed[name], image, index)
            results[name][image] = result
            print(f"{name} {image.name}: {result['seconds']:.0f} s {result['steps']} {result['error'] or ''}", flush=True)
    for image in images:
        lines.append(f"| {image.name} | " + " | ".join(
            (f"{results[n][image]['seconds']:.0f} s: " + ", ".join(f"{s} {t}" for s, t in results[n][image]["steps"].items())
             + (f"; error {results[n][image]['error']}" if results[n][image]["error"] else "")
             + (f"; windows {sorted(results[n][image]['windows'])}" if results[n][image]["windows"] else ""))
            for n in names) + " |")
    versions = sorted({r["version"] for n in names for r in results[n].values() if r["version"]})
    for version in versions:
        sources = {n: checksums(installed[n][0] / "home" / "gen" / version / "src") for n in names}
        objects = {n: checksums(installed[n][0] / "home" / "gen" / version / "objects") for n in names}
        first = names[0]
        for n in names[1:]:
            changed = sorted(k for k in set(sources[first]) | set(sources[n]) if sources[first].get(k) != sources[n].get(k))
            built = sorted(k for k in set(objects[first]) | set(objects[n])
                           if k.endswith(".o") and objects[first].get(k) != objects[n].get(k))
            lines.append(f"| {version}: C code {first} and {n} | {len(sources[n])} files, {differ(changed)} |")
            lines.append(f"| {version}: objects {first} and {n} | {len(objects[n])} files, {differ(built)} |")
        for n in names:
            lines.append(f"| {version}: game with {n} | {play(*installed[n], version)} |")
    report = "\n".join(lines)
    (OUT / "report.md").write_text(report + "\n", encoding="utf-8")
    print(report)


if __name__ == "__main__":
    main()
