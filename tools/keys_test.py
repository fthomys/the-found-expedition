"""Press the keys and move the mouse in a level, and tell from the game's memory what Harry did.

    python tools/keys_test.py                         every check, on the disc the player plays
    python tools/keys_test.py germany europe usa france     on several discs side by side
    python tools/keys_test.py germany --only sling throw    these alone; the names are in CHECKS below
    python tools/keys_test.py germany --show          what was read in each check

A check sends keys as runtime/script.c takes them (`key w 800`, `mouse 300 0`) and compares the states Harry
goes through (docs/game-notes/harry.md) and the way the camera looks. The program runs without a window, so
the real keyboard and mouse have no part in it. Logs and pictures go to build/runs/keys-<version>-<group>/.
"""

import argparse
import math
import struct
import sys
import threading
import time

from levels import Session
from resource_names import name_hash
from run import ROOT, append_line, version_here, write_png
from script_functions import VERSIONS, Program

# docs/game-notes/objects.md: Harry.
SPEED, PLACE, CLOCK, STATE, TURN, BACKWARDS, THINGS, AIM, HANDS = 0x344, 0x320, 0x3D0, 0x3DC, 0x340, 0x44C, 0x93C, 0x1308, 0xB88
HAND = 0x10
# What he has learned: 1 or 0.
RISING, BREAKDANCE, DASH, DIVE, SMASH = 0x1904, 0x1914, 0x191C, 0x1924, 0x192C
JUMPS, CROUCHES = {0x09, 0x1A}, {0x16, 0x34}
SPINS = {0x29, 0x2A}
STRIKES = {0x27, 0x28, 0x2A, 0x29, 0x31, 0x32, 0x3F}
SLING, THROW, TOSS = {0x13}, {0x4A, 0x4B}, {0x4C, 0x7C}
# How high "yes" stands when the game asks whether to save, to quit and to save over a place. The longer the text, the lower.
# Those of France were never looked at.
YES = {"germany": (0.642, 0.744, 0.694), "europe": (0.642, 0.642, 0.6625), "usa": (0.642, 0.642, 0.6625)}
YES["france"] = YES["germany"]


def as_float(word):
    return struct.unpack("<f", struct.pack("<I", word))[0]


def turned(before, after):
    """From one angle to the other, -pi to pi."""
    return (after - before + math.pi) % (2 * math.pi) - math.pi


class Player:
    def __init__(self, version, group, level, options=(), folder=None):
        self.version, self.xbe = version, Program(ROOT / "orig" / version / "default.xbe")
        self.folder = folder or ROOT / "build" / "runs" / f"keys-{version}-{group}"
        self.session = Session(version, self.folder, self.xbe, options)
        self.notes = []
        if not self.session.begin_game() or not self.session.load(name_hash(level)):
            self.session.close()
            raise RuntimeError(f"{level} does not load, see {self.folder / 'run.log'}")
        time.sleep(5)
        self.harry = self.session.ask("GetHarryPointer")

    def send(self, line):
        append_line(self.session.calls, line)

    def call(self, text):
        self.send(self.xbe.encode_call(text))

    def read(self, *offsets):
        words = self.session.peek([self.harry + offset for offset in offsets])
        if words is None:
            raise RuntimeError("the game does not answer")
        return words

    def floats(self, *offsets):
        return [as_float(word) for word in self.read(*offsets)]

    def view(self):
        """The way the camera looks, seen from above."""
        x, y = self.floats(BACKWARDS, BACKWARDS + 4)
        return math.atan2(-y, -x)

    def states(self, seconds):
        """The states Harry goes through in this time."""
        seen, end = [], time.monotonic() + seconds
        while time.monotonic() < end:
            state = self.read(STATE)[0] & 0xFFFF
            if not seen or seen[-1] != state:
                seen.append(state)
        self.notes.append("states " + " ".join(f"{state:02X}" for state in seen))
        return seen

    def key(self, names, milliseconds, watch=0.0):
        self.send(f"key {names} {milliseconds}")
        return self.states(max(watch, milliseconds / 1000))

    def hand(self):
        things = self.read(THINGS)[0]
        return self.session.peek([things + HAND])[0]

    def saved(self, seconds=8):
        """Whether a saved game comes into the folder."""
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            if found := sorted((self.folder / "user" / "Saved games").glob("*.sav")):
                self.notes.append(f"saved {found[0].name}")
                return True
            time.sleep(0.3)
        return False

    def rest(self):
        time.sleep(0.8)

    def free_hands(self):
        """While he puts one thing away or takes another out, the game does not listen for the next."""
        time.sleep(0.4)
        end = time.monotonic() + 4
        while self.read(STATE)[0] & 0xFFFF in (0x17, 0x18, 0x19) and time.monotonic() < end:
            pass


def walks(player):
    """W, S, A and D go where the camera says."""
    good = True
    for names, way in (("w", 0), ("s", math.pi), ("d", -math.pi / 2), ("a", math.pi / 2)):
        view, before = player.view(), player.floats(PLACE, PLACE + 4)
        player.key(names, 700)
        after = player.floats(PLACE, PLACE + 4)
        x, y = after[0] - before[0], after[1] - before[1]
        off = abs(turned(view + way, math.atan2(y, x)))
        player.notes.append(f"{names}: {math.hypot(x, y):.1f} far, {math.degrees(off):.0f} degrees off")
        good &= math.hypot(x, y) > 3 and off < 0.8
        player.rest()
    return good


def moves(player):
    """Each key does what it says."""
    good = bool(JUMPS & set(player.key("space", 100, 0.8)))
    player.rest()
    good &= bool(JUMPS & set(player.key("keypad_2", 100, 0.8)))
    player.rest()
    good &= bool(CROUCHES & set(player.key("left_ctrl", 500, 0.8)))
    player.rest()
    good &= bool(STRIKES & set(player.key("mouse-left", 100, 0.8)))
    player.rest()
    good &= bool(STRIKES & set(player.key("keypad_4", 100, 0.8)))
    player.rest()
    good &= 0x2D in player.key("r", 900, 1.0)
    return good


def learned(player):
    """The moves Harry learns come from the keys the game's book names, and only once he has learned them."""
    def combine(*steps):
        """Presses each of (names, milliseconds held, seconds until the next one)."""
        seen = []
        for names, held, wait in steps:
            player.send(f"key {names} {held}")
            seen += player.states(wait)
        player.rest()
        return set(seen)

    def fast(*_):
        player.send("key w 1500")
        time.sleep(0.7)
        player.send("key left_shift 100")
        time.sleep(0.5)
        speed = player.floats(SPEED)[0]
        time.sleep(1.0)
        return speed

    def learn(*known):
        for offset in offsets:
            player.send(f"poke {player.harry + offset:08X} {int(offset in known)}")
        time.sleep(0.3)

    offsets = (RISING, BREAKDANCE, DASH, DIVE, SMASH)
    before = player.read(*offsets)
    tries = (
        ("rising strike", (RISING,), lambda: 0x2F in combine(("mouse-left", 60, 0.12), ("space", 60, 1.2))),
        ("breakdance", (BREAKDANCE,), lambda: bool(SPINS & combine(("left_ctrl", 700, 0.35), ("left_shift", 60, 1.2)))),
        ("smash", (SMASH,), lambda: 0x5A in combine(("space", 60, 0.3), ("space", 60, 0.2), ("mouse-left", 60, 1.2))),
        ("dash", (DASH,), lambda: fast() > 1.2 * walking),
        ("dive", (DASH, DIVE), lambda: 0x1C in combine(("w", 1500, 0.6), ("left_shift", 100, 0.25), ("space", 60, 1.2))),
    )
    good = True
    try:
        learn()
        walking = fast()
        for name, needs, does in tries:
            learn(*(offset for offset in offsets if offset not in needs[-1:]))
            without = does()
            player.rest()
            learn(*needs)
            # Two keys have to come within a few frames, which a busy computer does not always manage.
            for count in range(1, 4):
                known = does()
                player.rest()
                if known:
                    break
            player.notes.append(f"{name}: {'yes' if without else 'no'} without it, {'yes' if known else 'no'} with it, try {count}")
            good &= known and not without
    finally:
        for offset, value in zip(offsets, before):
            player.send(f"poke {player.harry + offset:08X} {value:X}")
    return good


def camera(player):
    """The mouse turns the camera, and to the right is to the right."""
    before = player.view()
    player.send("mouse 300 0")
    time.sleep(0.5)
    right = turned(before, player.view())
    player.send("mouse -600 0")
    time.sleep(0.5)
    left = turned(before, player.view())
    player.notes.append(f"300 counts turn {math.degrees(right):.0f} degrees, then 600 back {math.degrees(left):.0f}")
    return -1.0 < right < -0.5 and 0.5 < left < 1.0


def things(player):
    """1 to 4, Tab with an arrow and the wheel take a thing in his hand."""
    for thing in ("torch", "sling", "canteen"):
        player.call(f"HarryAddInventoryItem:{thing}")
    time.sleep(1)
    slots = player.session.peek([player.read(THINGS)[0] + 4 * i for i in range(4)])
    player.notes.append("cross " + " ".join(f"{slot:08X}" for slot in slots))
    good = sum(map(bool, slots)) >= 2
    for i, slot in enumerate(slots):
        if not slot:
            continue
        for names in (str(i + 1), "tab+" + ("up", "right", "down", "left")[i]):
            if player.hand() == slot:       # the same key puts it away
                player.key(names, 100)
                player.free_hands()
            player.key(names, 100)
            player.free_hands()
            player.notes.append(f"{names}: {player.hand():08X}")
            good &= player.hand() == slot
    before = player.hand()
    player.key("wheel-down", 0)
    player.free_hands()
    after = player.hand()
    player.key("wheel-up", 0)
    player.free_hands()
    player.notes.append(f"wheel: {before:08X}, {after:08X}, {player.hand():08X}")
    return good and after != before and player.hand() == before


def sling(player):
    """With the sling in his hand the mouse aims, and its left button draws and shoots."""
    player.call("HarryAddInventoryItem:sling")
    player.call("HarryQueueInventoryItem:sling")
    time.sleep(1.5)
    if not SLING & set(player.states(0.6)):
        return False
    turn, aim = player.floats(TURN, AIM)
    player.send("mouse 200 -100")
    time.sleep(0.4)
    turn_after, aim_after = player.floats(TURN, AIM)
    player.notes.append(f"aim {turned(turn, turn_after):.2f} {aim_after - aim:.2f}")
    player.send("key mouse-left 700")
    pulled = min(player.floats(HANDS)[0] for _ in range(6))
    let_go = max(player.floats(HANDS)[0] for _ in range(30))
    player.notes.append(f"band {pulled:.1f} {let_go:.1f}")
    return abs(turned(turn, turn_after) + 0.5) < 0.15 and abs(aim_after - aim) > 0.1 and pulled < -0.9 and let_go > 0.9


def throw(player):
    """The right button aims with TNT, the left one throws it."""
    player.call("HarryAddInventoryItem:tnt")
    player.call("HarryQueueInventoryItem:tnt")
    time.sleep(1.5)
    player.send("key mouse-right 2500")
    aims = THROW & set(player.states(1.2))
    throws = TOSS & set(player.key("mouse-left", 200, 0.8))
    time.sleep(3)
    return bool(aims and throws)


def buttons(player):
    """Jump on X and strike on A in a level, while A still chooses in a menu."""
    player.send("set pad-jump 7")
    player.send("set pad-strike 6")
    time.sleep(0.5)

    def push(button, seconds=0.8):
        append_line(player.session.pad, button)
        return set(player.states(seconds))

    jumps = JUMPS & push("x")
    player.rest()
    strikes = STRIKES & push("a")
    player.rest()
    push("start", 3)
    clock = player.floats(CLOCK)
    push("a", 2)        # opens the map, the first item
    push("b", 2)
    menu = clock == player.floats(CLOCK)
    push("b", 2)
    goes_on = clock != player.floats(CLOCK)
    player.send("set pad-jump 6")
    player.send("set pad-strike 7")
    player.notes.append(f"jumps {bool(jumps)}, strikes {bool(strikes)}, menu {menu}, goes on {goes_on}")
    return bool(jumps and strikes and menu and goes_on)


def switch(player):
    """In the menus of a Switch controller its A, to the right, chooses and its B, below, leads back."""
    player.send("controller 3")
    time.sleep(0.5)

    def push(button, seconds):
        append_line(player.session.pad, button)
        return set(player.states(seconds))

    push("start", 3)
    clock = player.floats(CLOCK)
    push("b", 2)        # to the right: opens the map
    push("a", 2)        # below: back to the first page
    menu = clock == player.floats(CLOCK)
    after = push("a", 2)
    goes_on = clock != player.floats(CLOCK)
    jumps = JUMPS & push("a", 1)
    player.send("controller 1")
    player.notes.append(f"menu {menu}, goes on {goes_on}, jumps on closing {bool(JUMPS & after)}, jumps {bool(jumps)}")
    return bool(menu and goes_on and not JUMPS & after and jumps)


# Seconds from the file to the "saved" on the page, which stays away for about three.
SAVING = 5


def leaves(player, click, pause, back):
    """Saves from the pause menu and quits there. Both ask first, with "no" chosen."""
    to_save, to_quit, _ = YES[player.version]
    pause()
    time.sleep(2)
    click(0.38, 0.467)          # "save"
    time.sleep(2.5)
    click(0.5, to_save)
    time.sleep(4)
    click(0.62, 0.24)
    if not player.saved():
        return False
    time.sleep(SAVING)
    click(0.5, 0.9)
    time.sleep(2)
    back()
    time.sleep(3)
    click(0.38, 0.545)          # "quit"
    time.sleep(2.5)
    click(0.5, to_quit)
    left = player.session.wait_for("GetHarryPointer", lambda harry: harry == 0, 15)
    player.notes.append(f"left the level {left}")
    return left


def overwrites(player, click):
    """Saves in the first place twice; the second time the game asks, with "no" chosen."""
    def saved_at():
        return [path.stat().st_mtime for path in (player.folder / "user" / "Saved games").glob("*.sav")]

    player.call("StartSaveUi")
    time.sleep(3)
    click(0.62, 0.24)
    if not player.saved():
        return False
    time.sleep(SAVING)
    before = saved_at()
    click(0.5, 0.9)             # "saved", with only an OK
    time.sleep(2)
    click(0.62, 0.24)
    time.sleep(2)
    click(0.5, YES[player.version][2])
    time.sleep(4)
    player.notes.append(f"the same place again {before != saved_at() and len(before) == len(saved_at())}")
    return before != saved_at() and len(before) == len(saved_at())


def clicks(player):
    def click(x, y):
        player.send(f"point {x} {y}")
        time.sleep(0.3)
        player.send("key mouse-left 80")
    return click


def save(player):
    """A click on a place saves there, and one on "yes" over what is there."""
    return overwrites(player, clicks(player))


def leave(player):
    """The mouse saves from the pause menu, then quits."""
    def escape():
        player.send("key escape 100")

    return leaves(player, clicks(player), escape, escape)


def pause(player):
    """Escape opens the notebook, goes back in it and closes it again."""
    def stands():
        before = player.floats(CLOCK)
        time.sleep(0.4)
        return before == player.floats(CLOCK)

    results = []
    for names in (["escape"], ["down", "down", "return"], ["escape"], ["escape"]):
        for name in names:
            player.send(f"key {name} 100")
            time.sleep(0.6)
        time.sleep(1.2)
        results.append(stands())
    player.notes.append(f"stands {results}")
    return results == [True, True, True, False]


def paddles(player):
    """On the raft W paddles ahead, A and D turn."""
    player.key("return", 100, 2)    # the question whether he is ready
    player.key("w", 2500)
    player.states(2)
    place = player.floats(PLACE, PLACE + 4)
    player.key("w", 4000)
    ahead = math.dist(place, player.floats(PLACE, PLACE + 4))
    turn = player.floats(0x33C)[0]
    states = player.key("a", 3000)
    left = turned(turn, player.floats(0x33C)[0])
    player.notes.append(f"{ahead:.1f} ahead, {left:.2f} to the left")
    return 0x6D in states and ahead > 5 and left > 0.2


def climbs(player):
    """On ice W climbs, one pick after the other."""
    player.key("return", 100, 2)
    player.key("w", 5000)
    height = player.floats(PLACE + 8)[0]
    states = player.key("w", 4000)
    up = player.floats(PLACE + 8)[0] - height
    player.notes.append(f"{up:.1f} up")
    return 0x38 in states and up > 5


CHECKS = {
    "walk": ("a14", walks), "move": ("a14", moves), "learned": ("a14", learned), "save": ("a14", save), "leave": ("a14", leave), "camera": ("a14", camera), "pause": ("a14", pause), "buttons": ("a14", buttons),
    "switch": ("a14", switch),
    "things": ("a14", things), "sling": ("a14", sling), "throw": ("a14", throw), "raft": ("o02", paddles),
    "ice": ("o04", climbs),
}
# Those of a group run one after the other in one program.
GROUPS = {"feet": ["walk", "move", "camera", "pause", "buttons", "switch"], "learned": ["learned", "save"], "hands": ["things", "sling", "throw"], "water": ["raft"], "ice": ["ice"],
          "leave": ["leave"]}


def run(version, group, names, show, results):
    player = None
    try:
        for name in names:
            level, check = CHECKS[name]
            if player is None:
                player = Player(version, group, level)
            player.notes = []
            try:
                good = check(player)
            except (RuntimeError, TypeError) as error:
                good = False
                player.notes.append(str(error))
            results.append((version, name, good, player.notes if show or not good else []))
            write_png(player.folder / f"{name}.png", *player.session.picture())
            if not player.session.running():
                break
            player.rest()
    except RuntimeError as error:
        results.append((version, group, False, [str(error)]))
    finally:
        if player:
            player.session.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("versions", nargs="*", metavar="VERSION")
    parser.add_argument("--only", nargs="+", choices=CHECKS, default=list(CHECKS), metavar="CHECK")
    parser.add_argument("--show", action="store_true")
    parser.add_argument("--jobs", type=int, default=3, help="programs at once")
    args = parser.parse_args()
    if wrong := set(args.versions) - set(VERSIONS):
        parser.error(f"no version {', '.join(sorted(wrong))}")

    results, slots, threads = [], threading.Semaphore(args.jobs), []
    for version in args.versions or [version_here()]:
        for group, names in GROUPS.items():
            if wanted := [name for name in names if name in args.only]:
                def work(version=version, group=group, wanted=wanted):
                    with slots:
                        run(version, group, wanted, args.show, results)
                threads.append(threading.Thread(target=work))
    for thread in threads:
        thread.start()
    for thread in threads:
        thread.join()
    for version, name, good, notes in sorted(results, key=lambda result: result[:2]):
        print(f"{version:8} {name:8} {'ok' if good else 'FAILED'}")
        for note in notes:
            print(f"    {note}")
    return 0 if results and all(good for _, _, good, _ in results) else 1


if __name__ == "__main__":
    sys.exit(main())
