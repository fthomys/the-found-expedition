"""Try the Windows installer without installing anything for real.

    python tools/installer_test.py                    pictures of every page, then the time
    python tools/installer_test.py --source dist/the-found-expedition --as-shipped
                                                      with the real program, packed as for players

Builds harmless copies of packaging/windows/installer.iss: another AppId, no icons, no
uninstaller, files only in build/installer-test. They run on a desktop of their own that
nobody sees, in English and German. A message box or a missing file is an error.
Needs Windows, Inno Setup 6.7 and Pillow.
"""

import argparse
import ctypes
import os
import re
import shutil
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from ctypes import wintypes
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
SCRIPT = ROOT / "packaging" / "windows" / "installer.iss"
OUT = ROOT / "build" / "installer-test"
DESKTOP = "found-expedition-test"
BUTTONS = {"en": ("Next", "Install", "Finish"), "de": ("Weiter", "Installieren", "Fertigstellen")}
STARTED, DONE = "Starting the installation process.", "Installation process succeeded."

user32 = ctypes.WinDLL("user32", use_last_error=True)
gdi32 = ctypes.WinDLL("gdi32", use_last_error=True)
kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
EACH = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
HANDLE, HWND, HDC = wintypes.HANDLE, wintypes.HWND, wintypes.HDC


class StartupInfo(ctypes.Structure):
    _fields_ = [("cb", wintypes.DWORD), ("reserved", wintypes.LPWSTR),
                ("desktop", wintypes.LPWSTR), ("title", wintypes.LPWSTR),
                ("numbers", wintypes.DWORD * 8), ("show", wintypes.WORD),
                ("reserved2", wintypes.WORD), ("reserved3", ctypes.c_void_p),
                ("handles", HANDLE * 3)]


class ProcessInfo(ctypes.Structure):
    _fields_ = [("process", HANDLE), ("thread", HANDLE),
                ("pid", wintypes.DWORD), ("tid", wintypes.DWORD)]


for function, result, arguments in (
        (user32.CreateDesktopW, HANDLE, [wintypes.LPCWSTR, ctypes.c_void_p, ctypes.c_void_p,
                                         wintypes.DWORD, wintypes.DWORD, ctypes.c_void_p]),
        (user32.SetThreadDesktop, wintypes.BOOL, [HANDLE]),
        (user32.EnumDesktopWindows, wintypes.BOOL, [HANDLE, EACH, wintypes.LPARAM]),
        (user32.EnumChildWindows, wintypes.BOOL, [HWND, EACH, wintypes.LPARAM]),
        (user32.GetWindowTextW, ctypes.c_int, [HWND, wintypes.LPWSTR, ctypes.c_int]),
        (user32.GetClassNameW, ctypes.c_int, [HWND, wintypes.LPWSTR, ctypes.c_int]),
        (user32.IsWindowVisible, wintypes.BOOL, [HWND]),
        (user32.IsWindowEnabled, wintypes.BOOL, [HWND]),
        (user32.GetWindowRect, wintypes.BOOL, [HWND, ctypes.c_void_p]),
        (user32.PostMessageW, wintypes.BOOL, [HWND, wintypes.UINT, wintypes.WPARAM,
                                              wintypes.LPARAM]),
        (user32.PrintWindow, wintypes.BOOL, [HWND, HDC, wintypes.UINT]),
        (user32.SendMessageW, wintypes.LPARAM, [HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM]),
        (user32.GetClientRect, wintypes.BOOL, [HWND, ctypes.c_void_p]),
        (user32.GetDC, HDC, [HWND]), (user32.ReleaseDC, ctypes.c_int, [HWND, HDC]),
        (gdi32.CreateCompatibleDC, HDC, [HDC]),
        (gdi32.CreateCompatibleBitmap, HANDLE, [HDC, ctypes.c_int, ctypes.c_int]),
        (gdi32.SelectObject, HANDLE, [HDC, HANDLE]),
        (gdi32.GetBitmapBits, wintypes.LONG, [HANDLE, wintypes.LONG, ctypes.c_void_p]),
        (gdi32.DeleteObject, wintypes.BOOL, [HANDLE]), (gdi32.DeleteDC, wintypes.BOOL, [HDC]),
        (kernel32.WaitForSingleObject, wintypes.DWORD, [HANDLE, wintypes.DWORD]),
        (kernel32.GetExitCodeProcess, wintypes.BOOL, [HANDLE, ctypes.c_void_p]),
        (kernel32.CloseHandle, wintypes.BOOL, [HANDLE])):
    function.restype, function.argtypes = result, arguments


def compiler():
    for folder in (os.environ.get("LOCALAPPDATA", "") + "/Programs",
                   os.environ.get("ProgramFiles(x86)", ""), os.environ.get("ProgramFiles", "")):
        if (found := Path(folder) / "Inno Setup 6" / "ISCC.exe").is_file():
            return found
    sys.exit("Inno Setup 6 is not installed")


def harmless(slow, as_shipped):
    """The installer's script, changed so that it touches nothing outside its folder."""
    text = SCRIPT.read_text(encoding="utf-8").replace("..\\..\\", f"{ROOT}\\")

    def change(pattern, new):
        nonlocal text
        text, times = re.subn(pattern, lambda _: new, text, flags=re.S | re.M)
        if times != 1:
            sys.exit(f"{SCRIPT.name} has changed, {pattern} is there {times} times")
    change(r"^AppId=.*?$", "AppId=found-expedition-test\nUninstallable=no")
    change(r"^DefaultDirName=.*?$", f"DefaultDirName={OUT}\\nowhere")
    change(r"^\[Icons\]\n.*?(?=^\[Run\])", "")
    change(r'(?<=^\[Run\]\n)Filename: "[^"]*"', 'Filename: "{sys}\\where.exe"')
    change("nowait postinstall skipifsilent", "nowait postinstall skipifsilent runhidden")
    if not as_shipped:
        change(r"^Compression=.*?$", "Compression=none")
        change(r"^SolidCompression=yes$", "SolidCompression=no")
    if slow:
        text += ("\n<event('CurInstallProgressChanged')>\n"
                 "procedure Slower(Done, All: Integer);\nbegin\n  Sleep(10);\nend;\n")
    return text


def build(name, source, slow=False, as_shipped=False, out=OUT):
    folder = out / name
    folder.mkdir()
    script = folder / "test.iss"
    script.write_text(harmless(slow, as_shipped), encoding="utf-8-sig")
    result = subprocess.run([compiler(), "/Q", f"/DSource={source}", f"/DOutput={folder}",
                             "/DVersion=test", script], capture_output=True, text=True,
                            errors="replace")
    setup = next(folder.glob("*-setup.exe"), None)
    if result.returncode or not setup:
        sys.exit(f"{name} does not compile\n{(result.stdout + result.stderr)[-2000:]}")
    return setup


def words(window, read=user32.GetWindowTextW):
    buffer = ctypes.create_unicode_buffer(400)
    read(window, buffer, 400)
    return buffer.value


def children(window):
    found = []
    user32.EnumChildWindows(window, EACH(lambda child, _: found.append(child) or True), 0)
    return [child for child in found if user32.IsWindowVisible(child)]


class Run:
    """One run of a test installer, or of another program with its own environment; leaving
    it ends whatever is still there."""

    def __init__(self, setup, name, *options, command=None, environment=None):
        self.name, self.folder = name, setup.parent / name
        self.target, self.log = self.folder / "installed", self.folder / "log.txt"
        self.desktop = user32.CreateDesktopW(f"{DESKTOP}-{name}", None, None, 0, 0x10000000, None)
        if not self.desktop or not user32.SetThreadDesktop(self.desktop):
            raise ctypes.WinError(ctypes.get_last_error())
        start, self.info = StartupInfo(desktop=f"{DESKTOP}-{name}"), ProcessInfo()
        start.cb = ctypes.sizeof(start)
        if not command:
            self.folder.mkdir()
            command = [setup, f"/DIR={self.target}", f"/LOG={self.log}", "/CURRENTUSER", "/NORESTART", *options]
        line = subprocess.list2cmdline(map(str, command))
        variables = environment and ctypes.create_unicode_buffer(
            "".join(f"{key}={value}\0" for key, value in {**os.environ, **environment}.items()) + "\0")
        self.began = time.monotonic()
        if not kernel32.CreateProcessW(None, ctypes.create_unicode_buffer(line), None, None, False,
                                       0x400 if variables else 0, variables, None, ctypes.byref(start),
                                       ctypes.byref(self.info)):
            raise ctypes.WinError(ctypes.get_last_error())

    def __enter__(self):
        return self

    def __exit__(self, *_):
        if kernel32.WaitForSingleObject(self.info.process, 0):
            subprocess.run(["taskkill", "/T", "/F", "/PID", str(self.info.pid)],
                           capture_output=True)
        kernel32.CloseHandle(self.info.thread)
        kernel32.CloseHandle(self.info.process)

    def windows(self):
        found = []
        user32.EnumDesktopWindows(self.desktop, EACH(lambda one, _: found.append(one) or True), 0)
        found = [one for one in found if user32.IsWindowVisible(one)]
        for one in found:
            if words(one, user32.GetClassNameW) in ("#32770", "TMessageForm"):
                said = " ".join(filter(None, (words(child) for child in children(one))))
                raise RuntimeError(f"{self.name}: a message box: {said}")
        return found

    def until(self, what, ask, limit=60):
        end = time.monotonic() + limit
        while time.monotonic() < end:
            self.windows()
            if result := ask():
                return result
            time.sleep(0.03)
        raise RuntimeError(f"{self.name}: waited {limit} s for {what}")

    def form(self):
        return next((one for one in self.windows()
                     if words(one, user32.GetClassNameW) == "TWizardForm"), None)

    def button(self, *names):
        return next((child for child in children(self.form())
                     if user32.IsWindowEnabled(child)
                     and words(child).replace("&", "").rstrip(" >") in names), None)

    def press(self, *names):
        user32.PostMessageW(self.until(f"the button {names}", lambda: self.button(*names)),
                            0xF5, 0, 0)

    def check_list(self):
        """On a screen, unlike in our pictures, the part of a list without entries shows the
        wrong piece of the map. Setup arranges the page only after the button is there."""
        count, height = 0x18B, 0x1A1
        end = time.monotonic() + 5
        while True:
            empty = []
            for one in children(self.form()):
                if words(one, user32.GetClassNameW) == "TNewCheckListBox":
                    room = wintypes.RECT()
                    user32.GetClientRect(one, ctypes.byref(room))
                    empty.append(room.bottom - user32.SendMessageW(one, count, 0, 0)
                                 * user32.SendMessageW(one, height, 0, 0))
            if empty and max(empty) <= 0:
                return
            if time.monotonic() > end:
                raise RuntimeError(f"{self.name}: empty pixels of the list on the last page: {empty}")
            time.sleep(0.05)

    def at(self, line):
        """When the installer's log has this line, in seconds of the day."""
        text = self.log.read_text(encoding="utf-8-sig", errors="replace") if self.log.exists() else ""
        found = re.search(r"(\d+):(\d+):(\d+\.\d+)\s+" + re.escape(line), text)
        return found and int(found[1]) * 3600 + int(found[2]) * 60 + float(found[3])

    def ended(self, limit=60):
        self.until("its end", lambda: not kernel32.WaitForSingleObject(self.info.process, 0), limit)
        code = wintypes.DWORD()
        kernel32.GetExitCodeProcess(self.info.process, ctypes.byref(code))
        if code.value:
            raise RuntimeError(f"{self.name}: ended with {code.value}")

    def picture(self, name):
        window, rect = self.form(), wintypes.RECT()
        user32.GetWindowRect(window, ctypes.byref(rect))
        width, height = rect.right - rect.left, rect.bottom - rect.top
        screen = user32.GetDC(None)
        memory = gdi32.CreateCompatibleDC(screen)
        bitmap = gdi32.CreateCompatibleBitmap(screen, width, height)
        before = gdi32.SelectObject(memory, bitmap)
        user32.PrintWindow(window, memory, 0)
        gdi32.SelectObject(memory, before)
        data = ctypes.create_string_buffer(width * height * 4)
        gdi32.GetBitmapBits(bitmap, len(data), data)
        Image.frombuffer("RGB", (width, height), data, "raw", "BGRX", 0, 1).save(
            self.folder / f"{name}.png")
        gdi32.DeleteObject(bitmap)
        gdi32.DeleteDC(memory)
        user32.ReleaseDC(None, screen)


def complete(run, source):
    """Every file arrived with its size."""
    wanted = {path.relative_to(source): path.stat().st_size
              for path in source.rglob("*") if path.is_file()}
    there = {path.relative_to(run.target): path.stat().st_size
             for path in run.target.rglob("*") if path.is_file()}
    if wanted != there:
        raise RuntimeError(f"{run.name}: {len(there)} of {len(wanted)} files are right")
    shutil.rmtree(run.target)


def through(setup, source, language, name, pictures):
    """All pages with the buttons, as a player does it."""
    onward, install, finish = BUTTONS[language]
    with Run(setup, name, f"/LANG={language}") as run:
        run.until("the window", run.form)
        opened = time.monotonic() - run.began
        page = 0
        while not run.at(STARTED):
            if page > 8:
                raise RuntimeError(f"{name}: does not start to install")
            if run.button(onward, install):
                page += 1
                time.sleep(0.5)
                if pictures:
                    run.picture(f"page-{page}")
                run.press(onward, install)
                time.sleep(0.3)
        step = 0
        while not run.at(DONE):
            run.windows()
            if pictures:
                step += 1
                run.picture(f"installing-{step:02}")
            time.sleep(0.5 if pictures else 0.05)
        run.until("the last page", lambda: run.button(finish))
        run.check_list()
        if pictures:
            time.sleep(0.5)
            run.picture("finished")
        took = run.at(DONE) - run.at(STARTED)
        run.press(finish)
        run.ended()
        complete(run, source)
    return f"{name}: window after {opened:.1f} s, installed in {took:.1f} s"


def silent(setup, source):
    with Run(setup, "silent", "/VERYSILENT", "/SUPPRESSMSGBOXES") as run:
        run.until("the end", lambda: run.at(DONE), 300)
        run.ended()
        complete(run, source)
        return f"silent: installed in {run.at(DONE) - run.at(STARTED):.1f} s"


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--source", type=Path, help="the folder to install; default made-up files")
    parser.add_argument("--as-shipped", action="store_true", help="compressed as for players")
    options = parser.parse_args()
    user32.SetProcessDPIAware()
    shutil.rmtree(OUT, ignore_errors=True)
    small, source = OUT / "small", OUT / "source"
    for folder, files in ((small, 12), (source, 60)):
        folder.mkdir(parents=True)
        for number in range(files):
            (folder / f"part-{number:02}.bin").write_bytes(os.urandom(1 << 21))
    if options.source:
        source = options.source.resolve()

    with ThreadPoolExecutor(2) as pool:
        look = pool.submit(build, "look", small, slow=True)
        real = pool.submit(build, "real", source, as_shipped=options.as_shipped)
        look, real = look.result(), real.result()
    # A thread that had a window cannot change its desktop, so each run gets a new one.
    with ThreadPoolExecutor(2) as pool:
        for line in pool.map(lambda language: through(look, small, language, language, True),
                             BUTTONS):
            print(line, "(slowed down for the pictures)")
    # Alone, for the time.
    for work in (lambda: through(real, source, "en", "quick", False),
                 lambda: silent(real, source)):
        with ThreadPoolExecutor(1) as pool:
            print(pool.submit(work).result())
    print(f"pictures in {OUT / 'look'}")


if __name__ == "__main__":
    try:
        main()
    except RuntimeError as problem:
        sys.exit(str(problem))
