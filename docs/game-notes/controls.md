# Controls

What the game asks its controllers for, and how it moves Harry with the answers. The functions are in
[addresses.md](addresses.md#controls), the fields in [objects.md](objects.md#controls).

## Actions

No part of the game asks for a button. It asks whether an action is held, was just pressed or was just let go, by
its number. A table at 0x00457A10 has the buttons of each, 12 bytes a row: the action, a mask of buttons that all
have to be down, and which row the player may change on the page "Map" of the options (0: none). An action with
several rows has several ways.

| Actions | Buttons |
|---|---|
| 1 to 4 `NAVIGATE_UP`, `_DOWN`, `_LEFT`, `_RIGHT` | directional pad and both sticks |
| 5 `SELECT`, 6 `CANCEL` | A; B or Back |
| 7 `QUIT`, 8 `PAUSE`, 9 `START_GAME` | Start |
| 10, 11 `SPIN_CAMERA_RIGHT`, `_LEFT` | R, L |
| 13 `STRIKE`, 14 `JUMP`, 15 `SWIM` | X, A, A |
| 16 `CROUCH`, 18 `SUBMERGE` | Y |
| 17 `SNEAK`, 19 `LOOK_AROUND`, 20 `HEROIC_SHIFT` | black, white, B |
| 27 to 30 `PENGUIN_SLIDE`, a jump, `SCORPION_ATTACK`, `MONKEY_JUMP` | X, A, X, A |
| 32, 33 `MAP_NAVIGATE_NEXT`, `_PREV` | down and right, up and left |
| 34 `SKIP_CINEMATIC`, 35 `DISMISS_DIALOG` | A or Start; A |
| 36 to 39 `TOGGLE_QUICK_ITEM0` to `3` | directional pad: up, right, down, left. Held for half a second it opens the choice of another thing for that place |
| 40 to 43 `DPAD_ONLY_NAVIGATE_...` | directional pad |
| 44 `ENABLE_CHEAT` | L and R |
| 45 to 52 `EXIT_EMULATOR`, `EMULATOR_...` | the Atari games: R; directional pad or left stick, A or B, X or Y, L for its reset switch |
| 54, 55 `SKIP_THIS_INTRO_SCREEN`, `SKIP_ALL_INTRO_SCREENS` | A, Start |
| 56, 57 `SLING_ROLL_LEFT`, `_RIGHT` | L, R |
| 58 `DISPLAY_LEGEND`, 59 `NEXT` | X, A |

The names are in the program, and 0x00351940 gives them their numbers. In a mask 0x01 is white, 0x02 black, 0x04 L,
0x08 R, 0x10 Y, 0x20 B, 0x40 A, 0x80 X, 0x100 Back, 0x200 and 0x400 the sticks pressed, 0x800 Start, 0x1000 to 0x8000
the directional pad (up, right, down, left), 0x10000 to 0x80000 the left stick and 0x100000 to 0x800000 the right one in
the same order, from half of the way on.

Some questions use the press up: whoever asks next in the same frame gets a no. That is how Start closes the notebook
without opening it again.

## The sticks

The left stick walks. The right one is not for the camera: it moves Harry's hands and what they hold. What he makes
of it depends on the thing ([harry.md](harry.md#his-things)):

| In his hand | Right stick |
|---|---|
| nothing, torch, shield, canteen, pickaxe | up, down and to the sides move it |
| pickaxe | down spins with it |
| sling | he aims all the time he stands. Down pulls the band, a flick up shoots; let go after the band was pulled all the way, it is the super shot |
| TNT, stink bomb | down aims (`throwintro`, `throwidle`), then up throws; up alone tosses it |

| Where | What the sticks do |
|---|---|
| aiming with the sling, and to throw | the left one turns Harry by 2 radians a second and raises the aim by 1.5, from -0.9 to 1.2 |
| `lookaround` | where the left stick is, is where he looks |
| `icepicking` | each has one of the picks. It has to rest in the middle, then go more than 0.95 of the way. The next stroke may come 0.2 s later upwards, 0.3 s down and 0.4 s to the side; one that comes too early slips |
| vines | the left one swings, the right one climbs. L and R turn him |
| `raftwater` | up and down of each is one of his arms |

## The follow camera

It keeps where it is as an angle around Harry, a height as an angle and a distance, and moves each of the three towards
one it wants (0x00043C00). So it swings back behind Harry when only the first are changed, and stays when both are.

## The keys of the PC version

From its ReadMe and from the table in its `Start.exe`, which agree:

| Key | Does | Key | Does |
|---|---|---|---|
| W, S, A, D | walk | keypad 2 | jump |
| arrow keys | the hands | keypad 8 | crouch |
| keypad 5 and an arrow | another thing | keypad 4 | strike |
| Escape | pause | keypad 6 | run, and back in menus |
| Enter | choose | keypad 1 | look around |
| Space | back in menus | keypad 3 | sneak |
| | | keypad 7, 9 | turn the camera |

Its mouse does nothing.
