"""Check what the game tells Discord, without Discord.

    python tools/discord_test.py                 all versions at once
    python tools/discord_test.py usa             only this one

A stand-in takes the place of the Discord app on a pipe of its own (FE_DISCORD), so
nobody's profile changes. The game runs without a window from the main menu into two
levels. On the way the setting is switched off and on, and the stand-in hangs up once.
Every message is printed; a missing or wrong one is an error.
"""

import json
import os
import queue
import re
import socket
import struct
import sys
import threading
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from levels import Session, append_line
from run import unpacked
from script_functions import Program

ROOT = Path(__file__).resolve().parent.parent
APPLICATION = re.search(r'define APPLICATION "(\d+)"',
                        (ROOT / "runtime" / "discord.c").read_text(encoding="utf-8"))[1]
HANDSHAKE, FRAME = 0, 1
MENU = {"germany": "Im Hauptmenü", "europe": "In the main menu", "usa": "In the main menu",
        "france": "Dans le menu principal"}


class StandIn:
    """Answers like the Discord app and keeps what it was told: an activity, or "gone"."""

    def __init__(self, folder, name):
        self.start = rf"\\.\pipe\fe-test-{name}-" if os.name == "nt" else f"{folder}/"
        self.said, self.hang_up = queue.Queue(), False
        self.ready = threading.Event()
        threading.Thread(target=self.serve, daemon=True).start()
        self.ready.wait(10)

    def connections(self):
        """Files to read from and write to, one after another."""
        path = self.start + "discord-ipc-0"
        if os.name == "nt":
            import _winapi
            import msvcrt
            while True:
                pipe = _winapi.CreateNamedPipe(path, _winapi.PIPE_ACCESS_DUPLEX, _winapi.PIPE_WAIT,
                                               1, 65536, 65536, 0, 0)
                self.ready.set()
                try:
                    _winapi.ConnectNamedPipe(pipe)
                except OSError as error:
                    if error.winerror != _winapi.ERROR_PIPE_CONNECTED:
                        raise
                yield os.fdopen(msvcrt.open_osfhandle(pipe, os.O_BINARY), "r+b", buffering=0)
        listener = socket.socket(socket.AF_UNIX)
        listener.bind(path)
        listener.listen()
        self.ready.set()
        while True:
            yield listener.accept()[0].makefile("rwb", buffering=0)

    def serve(self):
        for pipe in self.connections():
            try:
                while (message := self.read(pipe)) is not None:
                    kind, body = message
                    if kind == HANDSHAKE:
                        if body != {"v": 1, "client_id": APPLICATION}:
                            self.said.put(f"wrong handshake {body}")
                        self.write(pipe, {"cmd": "DISPATCH", "evt": "READY", "data": {"v": 1}})
                    else:
                        self.said.put(body["args"]["activity"])
                        self.write(pipe, {"cmd": body["cmd"], "evt": None, "nonce": body["nonce"]})
                    if kind == FRAME and self.hang_up:
                        self.hang_up = False
                        break
            except OSError:
                pass
            try:
                pipe.close()
            except OSError:
                pass
            self.said.put("gone")

    @staticmethod
    def read(pipe):
        def exactly(size):
            data = b""
            while len(data) < size:
                if not (part := pipe.read(size - len(data))):
                    return None
                data += part
            return data
        if not (head := exactly(8)):
            return None
        kind, length = struct.unpack("<II", head)
        return kind, json.loads(exactly(length).decode("utf-8"))

    @staticmethod
    def write(pipe, body):
        data = json.dumps(body).encode()
        pipe.write(struct.pack("<II", FRAME, len(data)) + data)


def check(version):
    folder = ROOT / "build" / "runs" / f"discord-{version}"
    folder.mkdir(parents=True, exist_ok=True)
    stand_in = StandIn(folder, f"{os.getpid()}-{version}")
    session = Session(version, folder / "run", Program(ROOT / "orig" / version / "default.xbe"),
                      env={"FE_DISCORD": stand_in.start}.items())

    def told(what, right, seconds=30):
        """The next thing the stand-in hears that is `right`."""
        end = time.monotonic() + seconds
        others = []
        while time.monotonic() < end and session.running():
            try:
                said = stand_in.said.get(timeout=1)
            except queue.Empty:
                continue
            if right(said):
                print(f"{version}: {what}: " + (said if isinstance(said, str) else
                      f"{said['details']} / {said.get('state', '-')}"), flush=True)
                return said
            others.append(said)
        raise RuntimeError(f"{version}: {what}: not in {seconds} s, but {others}")

    def in_level(said):
        return isinstance(said, dict) and said["details"] != MENU[version] and "%" in said.get("state", "")

    try:
        menu = told("main menu", lambda said: isinstance(said, dict) and said["details"] == MENU[version])
        if "state" in menu:
            raise RuntimeError(f"{version}: the menu has a second line: {menu}")
        if not session.begin_game():
            raise RuntimeError(f"{version}: no level")
        first = told("first level", in_level)
        session.load(session_level(version, "b01"))
        second = told("second level", lambda said: in_level(said) and said["details"] != first["details"])
        append_line(session.calls, "set discord 0")
        told("switched off", lambda said: said == "gone", 5)
        append_line(session.calls, "set discord 1")
        told("switched on", lambda said: said == second, 5)
        stand_in.hang_up = True
        session.load(session_level(version, "a05"))
        told("hung up", lambda said: said == "gone", 30)
        told("found again", in_level, 30)
        return second
    finally:
        session.close()


def session_level(version, name):
    from resource_names import name_hash
    return name_hash(name)


def main():
    versions = sys.argv[1:] or unpacked()
    with ThreadPoolExecutor(len(versions)) as pool:
        whole = list(pool.map(check, versions))
    print(json.dumps(whole[0], indent=2, ensure_ascii=False))


if __name__ == "__main__":
    try:
        main()
    except RuntimeError as problem:
        sys.exit(str(problem))
