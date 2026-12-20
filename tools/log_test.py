"""Try the log levels: a start through the launcher, the level changed while the game runs.

    python tools/log_test.py
    python tools/log_test.py usa

The launcher runs without a window in build/runs/log-test, starts the disc, and the game's
setting log-level goes to 5, 1 and 3 in turn, as the notebook would change it. It fails
unless Error keeps none of the game's lines, Trace keeps many, and Info keeps few after the
start. The log is build/runs/log-test/user/the-found-expedition.log.
"""

import argparse
import os
import shutil
import subprocess
import sys
import time

from run import ROOT, append_line, version_here
from script_functions import VERSIONS, Program

FOLDER = ROOT / "build" / "runs" / "log-test"


def children(pid):
    if sys.platform == "win32":
        query = f"(Get-CimInstance Win32_Process -Filter 'ParentProcessId={pid}').ProcessId"
        out = subprocess.run(["powershell", "-NoProfile", "-Command", query], capture_output=True, text=True).stdout
    else:
        out = subprocess.run(["pgrep", "-P", str(pid)], capture_output=True, text=True).stdout
    return [int(word) for word in out.split()]


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("version", nargs="?", choices=VERSIONS, help="the one played when left out")
    args = parser.parse_args()
    args.version = args.version or version_here()

    shutil.rmtree(FOLDER, ignore_errors=True)
    user = FOLDER / "user"
    user.mkdir(parents=True)
    disc = VERSIONS.index(args.version) + 1
    (user / "settings.ini").write_text(f"log-level = 3\ndisc = {disc}\nwindow-size = 1\ndiscord = 0\n")
    script, calls, log = FOLDER / "script.txt", FOLDER / "calls.txt", user / "the-found-expedition.log"
    calls.write_text("")
    # The Play entry of the page with the discs, in design pixels.
    script.write_text("until main\nclick 560 310\nuntil game\nuntil error\nquit\n")
    program = ROOT / "build" / "release" / "bin" / ("the-found-expedition" + (".exe" if sys.platform == "win32" else ""))
    environment = {**os.environ, "FE_HIDE_WINDOW": "1", "FE_LAUNCHER_SCRIPT": str(script), "RECOMP_MUTE": "1",
                   "RECOMP_RUMBLE": "0", "FE_CALLS": str(calls)}
    xbe = Program(ROOT / "orig" / args.version / "default.xbe")
    launcher = subprocess.Popen([program, "--home", ROOT, "--user-dir", user], env=environment, cwd=ROOT,
                                stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    lines = lambda: log.read_text(encoding="utf-8", errors="replace").count("\n") if log.exists() else 0
    try:
        end = time.monotonic() + 60
        while time.monotonic() < end and "[BOOT] " + args.version not in (log.read_text("utf-8", "replace") if log.exists() else ""):
            time.sleep(0.2)
        time.sleep(8)
        added = {}
        for level in (5, 1, 3):
            append_line(calls, xbe.encode_call(f"set:log-level:{level}"))
            time.sleep(1.5)
            before = lines()
            time.sleep(4)
            added[level] = lines() - before
        for pid in children(launcher.pid):
            subprocess.run(["taskkill", "/F", "/PID", str(pid)] if sys.platform == "win32" else ["kill", "-9", str(pid)],
                           capture_output=True)
        launcher.wait(30)
    finally:
        if launcher.poll() is None:
            launcher.kill()
    kinds = {}
    for line in log.read_text(encoding="utf-8", errors="replace").splitlines():
        kind = line.split(" ", 2)[1] if line.count(" ") > 1 else "?"
        kinds[kind] = kinds.get(kind, 0) + 1
    print("lines by level:", kinds)
    print("new lines in 4 s at Error, Trace, Info:", added[5], added[1], added[3])
    if added[5] or added[1] < 50 or added[3] > 20:
        sys.exit("the levels do not keep what they should")
    print("as it should be")


if __name__ == "__main__":
    main()
