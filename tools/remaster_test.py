"""Go through the launcher's remaster without showing a window, with a stand-in for the net.

    python tools/remaster_test.py                    everything, about a minute
    python tools/remaster_test.py UltraSharp offline only these

Cases are the names of the models, `goes-on` after Cancel, `older` for a pack from before textures
with holes were made as they are now, `offline` and `damaged`. What the
launcher downloads is fetched once into build/upscaler-files/, from the addresses in
runtime/launcher/remaster.c. Each case has a scratch user folder in build/remaster-test/ with
a picture of the last page.
"""

import argparse
import functools
import http.server
import os
import re
import shutil
import subprocess
import sys
import threading
import time
import urllib.request

from launcher_pictures import prepared_home
from run import ROOT, read_bmp, version_here, write_png

OUT, FILES = ROOT / "build" / "remaster-test", ROOT / "build" / "upscaler-files"
MODELS = ["UltraSharp", "HDCube 3", "Remacri", "Nomos8kSC"]
CASES = [*MODELS, "goes-on", "older", "offline", "damaged"]
# From the first page to the choice of the model, and from there to the test's result.
TO_CHOICE = ["until main", "wait 300", "choose TOOLS", "until tools", "choose TEXTURES_PAGE", "until textures",
             "choose REMASTER", "until remaster", "wait 200", "key Tab"]
TO_RESULT = ["key Tab", "key Return", "wait 300", "until rested", "wait 300"]
WORK = ["key Return", "wait 300", "until rested", "wait 300"]
LACKS = 60      # textures of the pack that are to be made; for the rest empty files are there


def fetch():
    FILES.mkdir(parents=True, exist_ok=True)
    source = (ROOT / "runtime" / "launcher" / "remaster.c").read_text(encoding="utf-8")
    names = dict(re.findall(r'#define (\w+) "(https://[^"]+)"', source))
    system = {"win32": "windows", "darwin": "macos"}.get(sys.platform, "ubuntu")
    urls = [f"{names['RELEASE']}{system}.zip", names["VENOMALIA"],
            *(names[name] + end for name in ("KIM", "UPSCAYL", "CUSTOM") for end in (".param", ".bin"))]
    for url in urls:
        path = FILES / url.rsplit("/", 1)[1]
        if not path.exists():
            print("fetching", url, flush=True)
            draft = path.with_name(path.name + ".new")
            urllib.request.urlretrieve(url, draft)
            draft.rename(path)


class Quiet(http.server.SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass


def serve(folder):
    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), functools.partial(Quiet, directory=str(folder)))
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return f"http://127.0.0.1:{server.server_port}"


def go(case, version, url, steps, model=None, older=False):
    """The user folder, and what the launcher's log says of the remaster."""
    folder = OUT / case.replace(" ", "-")
    shutil.rmtree(folder, ignore_errors=True)
    prepared_home(folder / "home", version)
    arc = ROOT / "orig" / version / "textures.arc"
    os.link(arc, folder / "home" / "orig" / version / "textures.arc")
    user = folder / "user"
    user.mkdir()
    (user / "settings.ini").write_text("launcher-language = 1\n", encoding="utf-8")
    if model:
        pack = user / "Texture packs" / f"Remaster {model}"
        pack.mkdir(parents=True)
        names = [m[1].decode("latin-1") for m in re.finditer(rb"TXFL([^\0]{1,63})\0", arc.read_bytes())]
        files = [pack / (re.sub(r'[<>:"/\\|?*]', "_", name) + ".png") for name in names]
        for file in files[0 if older else LACKS:]:
            file.touch()
        if older:       # the first ones are from before the pack's method
            since = time.time() - 1000
            for file in files[:LACKS]:
                os.utime(file, (since - 1000, since - 1000))
        (pack / "remaster.txt").write_text(f"method 2 since {int(since * 1e9) if older else 0}\n", encoding="ascii")
    shot, script = folder / "page.bmp", folder / "script.txt"
    script.write_text("\n".join([*steps, f"shot {shot.as_posix()}", "wait 200", "quit", ""]), encoding="utf-8")
    program = ROOT / "build" / "release" / "bin" / ("the-found-expedition" + (".exe" if sys.platform == "win32" else ""))
    environment = {**os.environ, "FE_HIDE_WINDOW": "1", "RECOMP_MUTE": "1", "FE_UPSCALER_URL": url,
                   "FE_LAUNCHER_SCRIPT": str(script)}
    subprocess.run([program, "--user-dir", user, "--home", folder / "home"], env=environment, timeout=300,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    write_png(shot.with_suffix(".png"), *read_bmp(shot))
    shot.unlink()
    log = (user / "the-found-expedition.log").read_text(encoding="utf-8", errors="replace")
    return user, [line for line in log.splitlines() if "[remaster]" in line]


def try_case(case, version, good, bad):
    if case in ("offline", "damaged"):
        url, number = ("http://127.0.0.1:9", 1) if case == "offline" else (bad, 2)
        user, log = go(case, version, url, TO_CHOICE + TO_RESULT)
        return any(f"failed ({number})" in line for line in log) and not list(user.glob("Upscaler/*.*")), log
    model = MODELS[0] if case in ("goes-on", "older") else case
    steps = [*TO_CHOICE, *["key Right", "wait 100"] * MODELS.index(model), *TO_RESULT]
    if case == "goes-on":
        steps += ["key Return", "wait 3500", "key Escape", "until rested", "wait 300", *TO_RESULT]
    user, log = go(case, version, good, steps + WORK, model, case == "older")
    pack = user / "Texture packs" / f"Remaster {model}"
    made = [f for f in pack.glob("*.png") if f.stat().st_size]
    whole = made and all(f.read_bytes().endswith(b"IEND\xaeB`\x82") for f in made)
    if case == "older":
        whole = whole and any(re.search(r"\] (\d+) textures to make, \1 of them once more", line) for line in log)
    cancelled = any(line.endswith("cancelled") for line in log)
    return (whole and any("is complete" in line for line in log) and cancelled == (case == "goes-on")
            and not (user / "Upscaler" / "work").exists()), log


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("cases", nargs="*", metavar="CASE")
    args = parser.parse_args()
    if unknown := set(args.cases) - set(CASES):
        parser.error(f"no case {', '.join(sorted(unknown))}")

    version = version_here()
    fetch()
    wrong = OUT / "wrong-files"
    shutil.rmtree(wrong, ignore_errors=True)
    wrong.mkdir(parents=True)
    for file in FILES.iterdir():
        (wrong / file.name).write_text("not it\n", encoding="utf-8")
    good, bad = serve(FILES), serve(wrong)
    failed = 0
    for case in args.cases or CASES:
        fine, log = try_case(case, version, good, bad)
        print(f"{case}: {'as it should be' if fine else 'WRONG'}", flush=True)
        if not fine:
            failed += 1
            print("   " + "\n   ".join(log), flush=True)
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
