"""Let the launcher update itself, without GitHub and without touching what is installed.

    python tools/update_test.py                   Windows, with the program that is built
    python3 tools/update_test.py --packages dist  Linux and macOS, with the packages in it

A server on this computer stands in for GitHub (FE_UPDATE_URL). An old version in
build/update-test/ finds the new one there, fetches it, makes room for it and has to come
back as the new one, with its folders. Beside that GitHub is away, has nothing newer, sends
a damaged file, and the player cancels.

On Windows the server has a harmless copy of the installer (tools/installer_test.py, which
needs Inno Setup and Pillow), and everything runs on desktops nobody sees. On Linux there
is no window at all. On macOS the new version opens a window for a moment.
"""

import argparse
import hashlib
import json
import os
import plistlib
import shutil
import subprocess
import sys
import tarfile
import threading
import time
from concurrent.futures import ThreadPoolExecutor
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "build" / "update-test"
NAME = "the-found-expedition"
WINDOWS, MAC = sys.platform == "win32", sys.platform == "darwin"
OLD, NEW = "nightly-20260101-0000000", "nightly-20991231-fffffff"
# The middle of the note with the offer on the first page, in design pixels, and Cancel.
OFFER, CANCEL = "click 276 256", "click 560 550"
LOG = NAME + ".log"


class GitHub(ThreadingHTTPServer):
    def __init__(self, offered):
        super().__init__(("127.0.0.1", 0), Answer)
        self.name, self.data = offered.name, offered.read_bytes()
        self.checksum = hashlib.sha256(self.data).hexdigest()
        self.newer, self.seconds, self.fetched = True, 0.0, lambda: None
        self.asked = []
        threading.Thread(target=self.serve_forever, daemon=True).start()
        self.url = f"http://127.0.0.1:{self.server_address[1]}"

    def release(self):
        when = int(time.time()) + 3600 if self.newer else 1
        other = {"name": f"{NAME}-x-other-system.zip", "size": 1, "digest": "sha256:0",
                 "browser_download_url": f"{self.url}/other"}
        return {"html_url": f"{self.url}/page", "assets": [other, {
                    "name": self.name, "size": len(self.data), "digest": f"sha256:{self.checksum}",
                    "uploader": {"name": "a \"name\" in {brackets}]"},
                    "browser_download_url": f"{self.url}/{self.name}"}],
                "body": f"Notes \"with\" quotes.\n\n<!-- build sha=fffffff time={when} version={NEW} -->\n"}


class Answer(BaseHTTPRequestHandler):
    def do_GET(self):
        self.server.asked.append(self.path)
        if self.path in ("/tags/nightly", "/latest"):
            self.say(json.dumps(self.server.release(), indent=1).encode(), 1)
        elif self.path == f"/{self.server.name}":
            self.say(self.server.data, 40)
        else:
            self.send_error(404)

    def say(self, data, parts):
        self.send_response(200)
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        step = len(data) // parts + 1
        try:
            for at in range(0, len(data), step):
                # Before the end of the last part, because then it can go very fast.
                if parts > 1 and at + step >= len(data):
                    self.server.fetched()
                self.wfile.write(data[at:at + step])
                if parts > 1:
                    time.sleep(self.server.seconds / parts)
        except OSError:
            pass

    def log_message(self, *_):
        pass


# The packages --------------------------------------------------------------


class Setup:
    """What the Windows installer put somewhere, and a harmless installer with a new one."""

    def __init__(self, _):
        import installer_test

        self.program = ROOT / "build" / "release" / "bin" / f"{NAME}.exe"
        if not self.program.exists():
            sys.exit("Build the program first: python tools/build.py --program")
        source = OUT / "source"
        source.mkdir()
        shutil.copy2(self.program, source / self.program.name)
        (source / "version.txt").write_text(NEW + "\n", encoding="utf-8")
        (source / "more.bin").write_bytes(os.urandom(40 << 20))
        self.offered = installer_test.build("offered", source, out=OUT)

    def place(self, folder):
        shutil.copy2(self.program, folder / self.program.name)
        (folder / "version.txt").write_text(OLD + "\n", encoding="utf-8")
        return folder / self.program.name

    def is_new(self, folder):
        return (folder / "version.txt").read_text(encoding="utf-8").strip() == NEW and (folder / "more.bin").exists()


class Tar:
    def __init__(self, packages):
        self.offered = next(packages.glob(f"{NAME}-*.tar.gz"))

    def place(self, folder):
        with tarfile.open(self.offered) as archive:
            archive.extractall(folder, filter="tar")
        (folder / NAME / "version.txt").write_text(OLD + "\n", encoding="utf-8")
        return folder / NAME / NAME

    def is_new(self, folder):
        # Nothing of the old one may stay beside it.
        return ([path.name for path in folder.iterdir()] == [NAME]
                and (folder / NAME / "version.txt").read_text(encoding="utf-8").strip() != OLD)


class AppImage:
    def __init__(self, packages):
        self.offered = next(packages.glob(f"{NAME}-*.AppImage"))

    def place(self, folder):
        path = folder / "game.AppImage"
        path.write_bytes(self.offered.read_bytes() + b"old")
        path.chmod(0o755)
        return path

    def is_new(self, folder):
        return ([path.name for path in folder.iterdir()] == ["game.AppImage"]
                and (folder / "game.AppImage").stat().st_size == self.offered.stat().st_size)


class App:
    def __init__(self, packages):
        self.offered = next(packages.glob(f"{NAME}-*.dmg"))
        told = subprocess.run(["hdiutil", "attach", "-nobrowse", "-readonly", "-plist", self.offered], check=True,
                              capture_output=True).stdout
        volume = next(Path(one["mount-point"]) for one in plistlib.loads(told)["system-entities"]
                      if "mount-point" in one)
        self.app = OUT / next(volume.glob("*.app")).name
        subprocess.run(["ditto", volume / self.app.name, self.app], check=True)
        subprocess.run(["hdiutil", "detach", "-quiet", volume], check=True)

    def place(self, folder):
        app = folder / self.app.name
        subprocess.run(["ditto", self.app, app], check=True)
        (app / "Contents" / "Resources" / "version.txt").write_text(OLD + "\n", encoding="utf-8")
        return app / "Contents" / "MacOS" / NAME

    def is_new(self, folder):
        return ([path.name for path in folder.iterdir()] == [self.app.name]
                and (folder / self.app.name / "Contents" / "Resources" / "version.txt")
                .read_text(encoding="utf-8").strip() != OLD)


# The cases -----------------------------------------------------------------


def start(package, github, folder, *steps, url=None):
    """The old version with these steps; what its log says in the end."""
    user, script, installed = folder / "Benutzer ü", folder / "script.txt", folder / "installed"
    user.mkdir(parents=True)
    installed.mkdir()
    program = package.place(installed)
    (user / "settings.ini").write_text("launcher-language = 2\n", encoding="utf-8")
    script.write_text("\n".join(["until welcome", "until looked", "wait 100", *steps]) + "\n", encoding="utf-8")
    command = [program, "--user-dir", user, "--home", folder / "home"]
    # Should the new version forget its folders, it finds these and not the player's.
    wrong = str(folder / "wrong")
    environment = {"FE_UPDATE_URL": url or github.url, "FE_HIDE_WINDOW": "1", "RECOMP_MUTE": "1",
                   "FE_LAUNCHER_SCRIPT": str(script), "LOCALAPPDATA": wrong, "XDG_DATA_HOME": wrong}
    if WINDOWS:
        import installer_test

        with installer_test.Run(program, folder.name, command=command, environment=environment) as run:
            run.ended(90)
    else:
        if not MAC:
            environment |= {"SDL_VIDEO_DRIVER": "dummy", "SDL_RENDER_DRIVER": "software"}
        with open(folder / "output.txt", "w", encoding="utf-8") as output:
            code = subprocess.run(command, env={**os.environ, **environment}, stdout=output, stderr=output,
                                  timeout=120).returncode
        if code:
            raise RuntimeError(f"It ended with {code}.\n{(folder / 'output.txt').read_text(encoding='utf-8')}")
    return log_of(user, "putting") or log_of(user, "")


def log_of(user, text):
    """The log with this in it: the last one, or the one before."""
    for path in (user / LOG, user / f"{NAME}-previous.log"):
        said = path.read_text(encoding="utf-8", errors="replace") if path.exists() else ""
        if text in said:
            return said
    return ""


def expect(said, *wanted):
    for text in wanted:
        if text not in said:
            raise RuntimeError(f"\"{text}\" is missing in\n{said}")


def away(package, folder):
    expect(start(package, None, folder, OFFER, "wait 200", "quit", url="http://127.0.0.1:9"),
           "GitHub cannot be reached")


def current(package, folder):
    github = GitHub(package.offered)
    github.newer = False
    expect(start(package, github, folder, OFFER, "wait 200", "quit"), f"offers {NEW}")
    if len(github.asked) != 1:
        raise RuntimeError(f"It asked for {github.asked}.")


def damaged(package, folder):
    github = GitHub(package.offered)
    github.checksum = "0" * 64
    expect(start(package, github, folder, OFFER, "until error", "wait 200", f"shot {folder.as_posix()}/error.bmp",
                 "quit"), "The download is damaged")


def cancelled(package, folder):
    github = GitHub(package.offered)
    github.seconds = 20
    said = start(package, github, folder, OFFER, "until update", "wait 1000", CANCEL, "until welcome", "until looked",
                 "quit")
    if "putting" in said or said.count(f"offers {NEW}") != 2:
        raise RuntimeError(f"It went on.\n{said}")


def updated(package, folder):
    """The whole way. The new version runs the steps that are in the script by then."""
    github, shots, user = GitHub(package.offered), folder.as_posix(), folder / "Benutzer ü"

    def after_download():
        github.newer = False
        (folder / "script.txt").write_text(f"until welcome\nuntil looked\nwait 100\nshot {shots}/back.bmp\n"
                                           "wait 100\nquit\n", encoding="utf-8")

    github.seconds, github.fetched = 4, after_download
    said = start(package, github, folder, f"shot {shots}/offer.bmp", OFFER, "until update", "wait 1500",
                 f"shot {shots}/loading.bmp", "until never")
    expect(said, f"putting {NEW} in place")

    def wait_for(what, ask, end=time.monotonic() + 90):
        while not ask():
            if time.monotonic() > end:
                raise RuntimeError(f"{what}\n{sorted(path.name for path in (folder / 'installed').iterdir())}\n"
                                   + log_of(user, ""))
            time.sleep(0.2)

    def has_started():
        last = (user / LOG).read_text(encoding="utf-8", errors="replace") if (user / LOG).exists() else ""
        return "program folder" in last and "putting" not in last

    wait_for("The new version did not start.", has_started)
    try:
        # What `open` starts on a Mac gets no environment, so no steps either.
        if not MAC:
            wait_for("The new version did not find its way.", (folder / "back.bmp").exists)
        wait_for("It is not the new version.", lambda: package.is_new(folder / "installed"))
        wait_for("The download was left behind.", lambda: not any(user.glob(f"update/{NAME}*")))
    finally:
        if MAC:
            subprocess.run(["pkill", "-f", str(folder / "installed")])
    if (folder / "wrong").exists():
        raise RuntimeError("The new version did not get the folders of the old one.")


def keep_pictures():
    try:
        from PIL import Image
    except ImportError:
        return
    for path in OUT.glob("*/*/*.bmp"):
        Image.open(path).save(OUT / f"{path.parent.parent.name}-{path.parent.name}-{path.stem}.png")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--packages", type=Path, help="the folder tools/package.py wrote into")
    options = parser.parse_args()
    if not WINDOWS and not options.packages:
        parser.error("--packages is needed here")
    shutil.rmtree(OUT, ignore_errors=True)
    OUT.mkdir(parents=True)
    kinds = [Setup] if WINDOWS else [App] if MAC else [Tar, AppImage]
    packages = [kind(options.packages) for kind in kinds]
    failed = False
    with ThreadPoolExecutor(5) as pool:
        jobs = [(package, case, pool.submit(case, package, OUT / type(package).__name__ / case.__name__))
                for package in packages for case in (updated, away, current, damaged, cancelled)]
        for package, case, job in jobs:
            error = job.exception()
            failed |= error is not None
            print(f"{type(package).__name__}, {case.__name__}: {error or 'as it should be'}", flush=True)
    keep_pictures()
    return failed


if __name__ == "__main__":
    sys.exit(main())
