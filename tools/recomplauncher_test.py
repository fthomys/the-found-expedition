"""Do with recomplauncher.json what RecompLauncher does, without it and without a window.

    python tools/recomplauncher_test.py                  every case, on the disc played last
    python tools/recomplauncher_test.py usa prepare play  only these, on this disc
    python tools/recomplauncher_test.py --program DIR     with an unpacked package

`file` compares the settings in it with runtime/settings.c. `wrong` offers files that are no
disc, `prepare` sets a disc up, is cancelled on the way, goes on, and is asked again with and
without the copy. `play` starts the game as set up, with a setting changed from outside.
`updates` opens our launcher, which must not look for a new version then. `folder` unpacks a
disc from its folder. Everything is written into build/recomplauncher-test/.
"""

import argparse
import filecmp
import http.server
import json
import os
import re
import shutil
import subprocess
import sys
import threading
import time
from pathlib import Path

from run import take_version

ROOT = Path(__file__).resolve().parent.parent
SCRATCH = ROOT / "build" / "recomplauncher-test"
MANIFEST = json.loads((ROOT / "recomplauncher.json").read_text(encoding="utf-8"))
CASES = ["file", "wrong", "folder", "updates", "prepare", "play"]
SUFFIX = ".exe" if os.name == "nt" else ""


class Player:
    """The launcher's side: {install} is where the program is, {data} belongs to the game."""

    def __init__(self, program, data):
        self.program, self.data, self.work = program, data, data.parent / "work"
        self.work.mkdir(parents=True, exist_ok=True)
        data.mkdir(parents=True, exist_ok=True)

    def start(self, part, copy=None, more=(), **variables):
        arguments = [argument.replace("{data}", str(self.data)).replace("{input:game}", str(copy))
                     for argument in MANIFEST[part]["args"] if copy or "{input:game}" not in argument]
        kept = {key: value for key, value in os.environ.items() if not key.startswith(("FE_", "RECOMP"))}
        return subprocess.Popen([self.program, *arguments, *more], cwd=self.work, stdout=subprocess.PIPE,
                                stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, text=True, encoding="utf-8",
                                errors="replace", env={**kept, "RECOMPLAUNCHER": "1",
                                                       "RECOMPLAUNCHER_DATA": str(self.data), **variables},
                                start_new_session=os.name != "nt")

    def finish(self, *args, **kwargs):
        process = self.start(*args, **kwargs)
        lines = process.communicate(timeout=900)[0].splitlines()
        return process.returncode, lines

    def done(self):
        return all(Path(path.replace("{data}", str(self.data))).is_file() for path in MANIFEST["prepare"]["done"])


def end(process):
    """As the launcher's Cancel: the program and all it started, at once."""
    if os.name == "nt":
        subprocess.run(["taskkill", "/T", "/F", "/PID", str(process.pid)], capture_output=True)
    else:
        os.killpg(process.pid, 9)
    process.wait()


def need(condition, what):
    if not condition:
        raise SystemExit(f"recomplauncher_test: {what}")


def case_file(player, copy):
    source = (ROOT / "runtime" / "settings.c").read_text(encoding="utf-8")
    # Some have another standard on a phone, where there is no RecompLauncher: those behind #else count.
    for name, number in re.findall(r"(USUAL_\w+) = (\d+)", source.split("#else")[1]):
        source = source.replace(name, number)
    known = {name: (int(low), None if high[0].isalpha() else int(high), int(standard)) for name, low, high, standard in
             re.findall(r'\{ "([a-z-]+)", (\d+), (\w+), (\d+),', source)}
    for setting in MANIFEST["settings"]:
        for name, standard in setting["defaults"].items():
            need(name in known, f"{setting['id']}: there is no setting {name}")
            low, high, ours = known[name]
            need(int(standard) == ours, f"{name} is {ours} at first, not {standard}")
            for choice in setting["choices"]:
                value = int(choice["set"][name])
                need(low <= value and (high is None or value <= high), f"{name} cannot be {value}")
    program = [name for name in MANIFEST["start"]["program"] if name.endswith(".exe")]
    need(program == ["the-found-expedition.exe"], f"starts {program}")


def case_wrong(player, copy):
    for wrong in (ROOT / "README.md", ROOT / "no-such-file.iso", ROOT / "docs"):
        code, lines = player.finish("prepare", wrong)
        need(code and lines[-1].startswith("wrong-input game "), f"{wrong.name}: code {code}, {lines[-1:]}")
        print(f"  {wrong.name}: {lines[-1][17:]}")
    code, lines = player.finish("prepare")
    need(code, "prepared without a copy")
    need(not player.done(), "a refused copy counts as ready")
    code, _ = player.finish("start")
    need(str(code) in MANIFEST["exit_codes"], f"played without a disc, code {code}")


def case_folder(player, copy):
    unpacked, again = ROOT / "orig" / copy.version, player.data / "again"
    recomp = player.program.parent / f"recomp{SUFFIX}"
    if not recomp.is_file():
        recomp = player.program.parent / "translator" / "bin" / recomp.name
    subprocess.run([recomp, "disc", "unpack", unpacked, "-o", again], check=True, stdout=subprocess.DEVNULL)
    names = sorted(path.relative_to(unpacked) for path in unpacked.rglob("*") if path.is_file())
    need(names == sorted(path.relative_to(again) for path in again.rglob("*") if path.is_file()), "other files")
    _, differ, unread = filecmp.cmpfiles(unpacked, again, [str(name) for name in names], shallow=False)
    need(not differ and not unread, f"not the same: {differ + unread}")
    shutil.rmtree(again)


def case_updates(player, copy):
    asked = []

    class Handler(http.server.BaseHTTPRequestHandler):
        def do_GET(self):
            asked.append(self.path)
            self.send_error(404)

    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    script = player.work / "script.txt"
    picture = player.work / "tools.bmp"
    for managed in ("1", "0"):
        asked.clear()
        script.write_text(f"until looked\nwait 1500\nshot {picture.as_posix()}\nquit\n", encoding="utf-8")
        process = subprocess.run([player.program], cwd=player.work, timeout=60, capture_output=True, env={
            **os.environ, "RECOMPLAUNCHER": managed, "RECOMPLAUNCHER_DATA": str(player.data), "FE_HIDE_WINDOW": "1",
            "FE_LAUNCHER_SCRIPT": str(script), "FE_UPDATE_URL": f"http://127.0.0.1:{server.server_port}"})
        need(process.returncode == 0, f"our launcher ended with {process.returncode}")
        need(bool(asked) == (managed == "0"), f"RECOMPLAUNCHER={managed}: asked for {asked or 'nothing'}")
    server.shutdown()


def case_prepare(player, copy):
    process, seen = player.start("prepare", copy.image), 0.0
    for line in process.stdout:
        if line.startswith("progress "):
            now = float(line.split()[1])
            need(now >= seen, f"goes back from {seen} to {now}")
            seen = now
        if seen > 0.6:
            break
    need(seen > 0.6, "ended before it could be cancelled")
    end(process)
    process.stdout.close()
    need(not player.done(), "cancelled, and counts as ready")
    begin = time.monotonic()
    code, lines = player.finish("prepare", copy.image)
    need(code == 0 and player.done(), f"after Cancel: code {code}, {lines[-3:]}")
    print(f"  goes on after Cancel: {time.monotonic() - begin:.0f} s")
    for what, given in (("without the copy", None), ("with the copy", copy.image)):
        begin = time.monotonic()
        code, lines = player.finish("prepare", given)
        need(code == 0 and player.done() and lines[-1].startswith("progress 1.000 "), f"{what}: {code}, {lines[-3:]}")
        print(f"  again {what}: {time.monotonic() - begin:.1f} s, {lines[-1][15:]}")
    (player.data / "prepared.txt").write_text("0000000 before\n", encoding="utf-8")
    begin = time.monotonic()
    code, lines = player.finish("prepare")
    need(code == 0 and player.done(), f"after an update: code {code}, {lines[-3:]}")
    print(f"  after an update, without the copy: {time.monotonic() - begin:.1f} s")


def case_play(player, copy):
    need(player.done(), "the case play needs prepare before it")
    settings = player.data / "settings.ini"
    settings.write_text(re.sub(r"(?m)^render-scale = .*$", "render-scale=2", settings.read_text()), encoding="utf-8")
    before = {path for path in player.program.parent.iterdir()}
    process = player.start("start", more=["--headless", "--anti-aliasing", "2"])
    # Unread, it would fill up and stop the game.
    threading.Thread(target=process.stdout.read, daemon=True).start()
    log, limit = player.data / "the-found-expedition.log", time.monotonic() + 40
    while time.monotonic() < limit and process.poll() is None:
        time.sleep(1)
        text = log.read_text(encoding="utf-8", errors="replace") if log.is_file() else ""
        if re.search(r"\] settings:.*", text) and time.monotonic() > limit - 22:
            break
    running = process.poll() is None
    end(process)
    text = log.read_text(encoding="utf-8", errors="replace")
    need(running, f"the game ended by itself:\n{text[-1500:]}")
    need(" render-scale 2 " in text and " anti-aliasing 2 " in text, "the settings did not arrive")
    need(f"{copy.version} version" in text, "another disc was played")
    need("[CRASH]" not in text and "[ICALL]" not in text, "the log has a fault")
    need(before == {path for path in player.program.parent.iterdir()}, "wrote beside the program")
    print("  " + re.search(r"settings: .*", text)[0][:100])


class Copy:
    def __init__(self, version):
        self.version, self.image = version, None
        recomp = ROOT / "build" / "release" / "bin" / f"recomp{SUFFIX}"
        for image in sorted((ROOT / "orig").glob("*.iso")):
            found = subprocess.run([recomp, "disc", "version", image], capture_output=True, text=True).stdout.strip()
            if found == version:
                self.image = image


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("cases", nargs="*", metavar="[VERSION] CASE", help=", ".join(CASES))
    parser.add_argument("--program", type=Path, default=ROOT / "build" / "release" / "bin",
                        help="the folder with the program")
    args = parser.parse_args()
    if args.cases == ["file"]:      # needs neither a disc nor the program
        return case_file(None, None)
    version, cases = take_version(args.cases)
    copy = Copy(version)
    folder = SCRATCH / version
    if not cases or "prepare" in cases:
        shutil.rmtree(folder, ignore_errors=True)
    player = Player(args.program.resolve() / f"the-found-expedition{SUFFIX}", folder / "game data")
    for case in cases or CASES:
        need(case in CASES, f"no case {case}")
        begin = time.monotonic()
        print(f"{case}", flush=True)
        globals()[f"case_{case}"](player, copy)
        print(f"  fine, {time.monotonic() - begin:.0f} s", flush=True)


if __name__ == "__main__":
    sys.exit(main())
