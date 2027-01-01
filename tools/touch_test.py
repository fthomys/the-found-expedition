"""Play with fingers in a level, and tell from the game's memory what Harry did. Needs no phone.

    python tools/touch_test.py                         every check, on the disc the player plays
    python tools/touch_test.py germany europe usa france     on several discs side by side
    python tools/touch_test.py germany --only sling atari    these alone; the names are in CHECKS below
    python tools/touch_test.py germany --show          what was read in each check

The fingers go where runtime/touch.c has its buttons, on a screen like that of a large phone, and take the way real
ones take (`finger 1 down 0.9 0.8` in runtime/script.c). Only the drawing of the buttons is not tried. The program runs
without a window. Logs and pictures go to build/runs/touch-<version>-<group>/.
"""

import argparse
import math
import re
import sys
import threading
import time

import keys_test as keys
from levels import Session
from run import ROOT, append_line, version_here, write_png
from script_functions import VERSIONS, Program

# The size runtime/controls.c gives the screen, in points.
WIDE, HIGH = 832, 384
BUTTON = re.compile(r"\{ ICON_(\w+), (\w+), (\d+), (\d+), (\d+), ")
# The address of the emulator of the Atari games (docs/game-notes/addresses.md), and Pitfall! in the main menu.
ATARI = {"germany": 0x46D4C4, "france": 0x46D4E4, "europe": 0x4709A4, "usa": 0x4709A4}
PITFALL = (0.277, 0.449)
STICK = (0.16, 0.7)


def middles():
    """Where the middle of each button is, from the table in runtime/touch.c."""
    found = {}
    for name, corner, *numbers in BUTTON.findall((ROOT / "runtime" / "touch.c").read_text(encoding="utf-8")):
        x, y, size = map(int, numbers)
        x, y = x + size / 2, y + size / 2
        found[name] = ((x if corner.endswith("LEFT") else WIDE - x) / WIDE, (y if corner.startswith("ABOVE") else HIGH - y) / HIGH)
    return found


AT = middles()


class Hand:
    """Fingers for a player of tools/keys_test.py, or for a session alone."""

    def __init__(self, session):
        self.session = session

    def finger(self, what, at, number=1):
        append_line(self.session.calls, f"finger {number} {what} {at[0]:.4f} {at[1]:.4f}")

    def tap(self, at, held=0.08):
        self.finger("down", at)
        time.sleep(held)
        self.finger("up", at)

    def slide(self, *places, seconds=0.12, number=1):
        """Along these places without letting go, and then off."""
        self.finger("down", places[0], number)
        time.sleep(0.06)
        for start, end in zip(places, places[1:]):
            for step in range(1, 6):
                time.sleep(seconds / 5)
                self.finger("move", [a + (b - a) * step / 5 for a, b in zip(start, end)], number)
        self.finger("up", places[-1], number)

    def push(self, way, seconds, at=STICK, number=2):
        """The stick all the way in one direction, given as x and y upwards."""
        self.finger("down", at, number)
        end = (at[0] + 70 * way[0] / WIDE, at[1] - 70 * way[1] / HIGH)
        self.finger("move", end, number)
        time.sleep(seconds)
        self.finger("up", end, number)


def seen(player, seconds):
    return set(player.states(seconds))


def walk(player, hand):
    """The stick goes where the camera says."""
    good = True
    for way, angle in (((0, 1), 0), ((0, -1), math.pi), ((1, 0), -math.pi / 2), ((-1, 0), math.pi / 2)):
        view, before = player.view(), player.floats(keys.PLACE, keys.PLACE + 4)
        hand.push(way, 0.7)
        after = player.floats(keys.PLACE, keys.PLACE + 4)
        x, y = after[0] - before[0], after[1] - before[1]
        off = abs(keys.turned(view + angle, math.atan2(y, x)))
        player.notes.append(f"{way}: {math.hypot(x, y):.1f} far, {math.degrees(off):.0f} degrees off")
        good &= math.hypot(x, y) > 3 and off < 0.8
        player.rest()
    return good


def buttons(player, hand):
    """Each button does what its sign says, and pause opens the notebook."""
    good = True
    for name, states in (("JUMP", keys.JUMPS), ("STRIKE", keys.STRIKES), ("CROUCH", keys.CROUCHES), ("LOOK", {0x2D})):
        hand.tap(AT[name], 0.3)
        did = bool(states & seen(player, 0.8))
        player.notes.append(f"{name}: {'yes' if did else 'no'}")
        good &= did
        if name == "LOOK":      # stays on until the next tap
            hand.tap(AT[name])
        player.rest()

    def stands():
        before = player.floats(keys.CLOCK)
        time.sleep(0.4)
        return before == player.floats(keys.CLOCK)

    pages = []
    for name in ("PAUSE", "BACK"):
        hand.tap(AT[name])
        time.sleep(2)
        pages.append(stands())
    player.notes.append(f"stands {pages}")
    return good and pages == [True, False]


def taps(hand):
    # From the picture's height to the screen's, which leaves out the black lines above and below.
    return lambda x, y: hand.tap((x, (480 * y - 14) / 452))


def save(player, hand):
    """A tap on a place saves there, and one on "yes" over what is there."""
    return keys.overwrites(player, taps(hand))


def leave(player, hand):
    """Taps save from the pause menu, then quit."""
    return keys.leaves(player, taps(hand), lambda: hand.tap(AT["PAUSE"]), lambda: hand.tap(AT["BACK"]))


def camera(player, hand):
    """A swipe turns the camera, to the right to the right."""
    before = player.view()
    hand.slide((0.55, 0.45), (0.75, 0.45), seconds=0.3)
    time.sleep(0.3)
    right = keys.turned(before, player.view())
    player.notes.append(f"a fifth of the screen turns {math.degrees(right):.0f} degrees")
    return -1.6 < right < -0.3


def moves(player, hand):
    """What takes several buttons works with one thumb that slides, and run is not there before it is learned."""
    offsets = (keys.RISING, keys.BREAKDANCE, keys.DASH, keys.SMASH)

    def learn(*known):
        for offset in offsets:
            player.send(f"poke {player.harry + offset:08X} {int(offset in known)}")
        time.sleep(0.4)

    def again(wanted, does):
        """Two buttons have to come within a few frames, which a busy computer does not always manage."""
        for _ in range(3):
            does()
            if wanted & seen(player, 1.2):
                return True
            player.rest()
        return False

    def smash():
        for _ in range(2):
            hand.tap(AT["JUMP"], 0.06)
            time.sleep(0.2)
        hand.tap(AT["STRIKE"])

    before = player.read(*offsets)
    tries = (("rising strike", keys.RISING, {0x2F}, lambda: hand.slide(AT["STRIKE"], AT["JUMP"])),
             ("breakdance", keys.BREAKDANCE, keys.SPINS, lambda: (hand.finger("down", AT["CROUCH"]), time.sleep(0.3),
                                                                 hand.slide(AT["CROUCH"], AT["RUN"]))),
             ("smash", keys.SMASH, {0x5A}, smash))
    good = True
    try:
        for name, needs, states, does in tries:
            learn()
            does()
            without = bool(states & seen(player, 1.2))
            player.rest()
            learn(needs)
            known = again(states, does)
            player.rest()
            player.notes.append(f"{name}: {'yes' if without else 'no'} without it, {'yes' if known else 'no'} with it")
            good &= known and not without
    finally:
        for offset, value in zip(offsets, before):
            player.send(f"poke {player.harry + offset:08X} {value:X}")
    return good


def sling(player, hand):
    """A tap takes the next thing. Held, the large button draws the sling, moved it aims, let go it shoots; so does a tap."""
    player.call("HarryAddInventoryItem:sling")
    player.rest()
    before = player.hand()
    hand.tap(AT["ITEM"])
    player.free_hands()
    time.sleep(0.8)
    changed = player.hand() != before
    player.call("HarryQueueInventoryItem:sling")
    time.sleep(1.5)
    if not keys.SLING & seen(player, 0.6):
        player.notes.append(f"changed {changed}, no sling")
        return False
    def flicks():
        """The band goes up, which is what shoots; Harry's state stays the same."""
        return max(player.floats(keys.HANDS)[0] for _ in range(25)) > 0.9

    x, y = AT["SLING"]
    hand.finger("down", (x, y))
    time.sleep(0.3)
    pulled = max(player.floats(keys.HANDS)[0] for _ in range(6))
    turn = player.floats(keys.TURN)[0]
    for step in range(1, 6):
        hand.finger("move", (x + 0.015 * step, y))
        time.sleep(0.05)
    time.sleep(0.2)
    turned = keys.turned(turn, player.floats(keys.TURN)[0])
    hand.finger("up", (x + 0.075, y))
    shoots = flicks()
    time.sleep(1)
    hand.tap((x, y), 0.05)
    taps = flicks()
    player.notes.append(f"changed {changed}, band {pulled:.1f}, turned {turned:.2f}, shoots {shoots}, by a tap {taps}")
    return changed and pulled < -0.9 and turned < -0.05 and shoots and taps


def throw(player, hand):
    """TNT is held to aim and let go to throw, and a tap throws it too."""
    def ready():
        player.call("HarryAddInventoryItem:tnt")
        player.call("HarryQueueInventoryItem:tnt")
        time.sleep(1.5)

    ready()
    hand.finger("down", AT["HAND"])
    aims = keys.THROW & seen(player, 1.2)
    hand.finger("up", AT["HAND"])
    throws = keys.TOSS & seen(player, 0.9)
    time.sleep(3)
    ready()
    hand.tap(AT["HAND"], 0.05)
    taps = keys.TOSS & seen(player, 1.8)
    player.notes.append(f"aims {bool(aims)}, throws {bool(throws)}, by a tap {bool(taps)}")
    time.sleep(3)
    return bool(aims and throws and taps)


def raft(player, hand):
    """Each thumb has one of his arms."""
    hand.tap((0.5, 0.5))        # the question whether he is ready
    time.sleep(2)

    def both(seconds):
        ends = []
        for number, at in ((1, (0.8, 0.6)), (2, (0.2, 0.6))):
            hand.finger("down", at, number)
            ends.append((at[0], at[1] - 70 / HIGH))
            hand.finger("move", ends[-1], number)
        states = seen(player, seconds)
        for number, end in enumerate(ends, 1):
            hand.finger("up", end, number)
        return states

    # Begun during the count, as one does. Then he walks into the water, and at its other end the race is over.
    floats = any(0x6D in both(1.5) for _ in range(8))
    place = player.floats(keys.PLACE, keys.PLACE + 4)
    both(1.5)
    ahead = math.dist(place, player.floats(keys.PLACE, keys.PLACE + 4))
    turn = player.floats(0x33C)[0]
    hand.push((0, 1), 1.5, (0.8, 0.6))
    left = keys.turned(turn, player.floats(0x33C)[0])
    player.notes.append(f"floats {floats}, {ahead:.1f} ahead, the right arm alone turns {left:.2f}")
    return floats and ahead > 5 and left > 0.1


def ice(player, hand):
    """The stick held up strikes with one pick after the other."""
    hand.tap((0.5, 0.5))
    time.sleep(2)
    hand.push((0, 1), 5)
    height = player.floats(keys.PLACE + 8)[0]
    hand.push((0, 1), 4)
    up = player.floats(keys.PLACE + 8)[0] - height
    player.notes.append(f"{up:.1f} up")
    return player.read(keys.STATE)[0] & 0xFFFF == 0x38 and up > 5


CHECKS = {"walk": ("a14", walk), "buttons": ("a14", buttons), "camera": ("a14", camera), "moves": ("a14", moves),
          "save": ("a14", save), "leave": ("a14", leave),
          "sling": ("a14", sling), "throw": ("a14", throw), "raft": ("o02", raft), "ice": ("o04", ice), "atari": (None, None)}
# Those of a group run one after the other in one program.
GROUPS = {"feet": ["walk", "camera", "buttons"], "moves": ["moves", "save"], "hands": ["sling", "throw"], "raft": ["raft"], "ice": ["ice"],
          "atari": ["atari"], "leave": ["leave"]}


def atari(version, folder):
    """The main menu by taps, then Pitfall! with the stick and jump, its reset, and out again; and once with keys."""
    session = Session(version, folder, Program(ROOT / "orig" / version / "default.xbe"), ["--cheat-atari", "1"])
    hand, notes = Hand(session), []

    def runs():
        emulator = session.peek([ATARI[version]])
        return bool(emulator and emulator[0] and session.peek([emulator[0] + 0x18])[0])

    def begin():
        """Leads past the title and the page after it, whose turning takes no tap."""
        for _ in range(8):
            hand.tap(PITFALL)
            time.sleep(3.5)
            if runs():
                return True
        return False

    def picture():
        time.sleep(1.2)
        return session.picture()

    try:
        time.sleep(15)
        begins = begin()
        write_png(folder / "begins.png", *picture())
        hand.tap(AT["PAUSE"])
        time.sleep(0.5)
        first = picture()
        hand.push((1, 0), 1.2)
        hand.tap(AT["JUMP"])
        later = picture()
        write_png(folder / "played.png", *later)
        hand.tap(AT["AGAIN"], 0.3)
        time.sleep(1)
        write_png(folder / "again.png", *picture())
        still = runs()
        hand.tap(AT["BACK"], 0.2)
        time.sleep(3)
        ends = not runs()
        begin()
        write_png(folder / "keys.png", *picture())
        append_line(session.calls, "key return 100")
        time.sleep(0.5)
        first_keys = picture()
        append_line(session.calls, "key right 1200")
        time.sleep(1.2)
        by_keys = runs() and first_keys != picture()
        append_line(session.calls, "key escape 100")
        time.sleep(3)
        by_keys &= not runs()
        notes.append(f"begins {begins}, moves {first != later}, goes on {still}, back ends it {ends}, by keys {by_keys}")
        return begins and first != later and still and ends and by_keys, notes
    finally:
        session.close()


def run(version, group, names, show, results):
    folder, player = ROOT / "build" / "runs" / f"touch-{version}-{group}", None
    try:
        if group == "atari":
            good, notes = atari(version, folder)
            results.append((version, group, good, notes if show or not good else []))
            return
        for name in names:
            level, check = CHECKS[name]
            if player is None:
                player = keys.Player(version, group, level, folder=folder)
            player.notes = []
            try:
                good = check(player, Hand(player.session))
            except (RuntimeError, TypeError) as error:
                good = False
                player.notes.append(str(error))
            results.append((version, name, good, player.notes if show or not good else []))
            write_png(folder / f"{name}.png", *player.session.picture())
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
