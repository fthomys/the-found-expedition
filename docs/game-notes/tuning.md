# Tuning values and cheats

## Tuning values

At its start the game registers 70 of its values by name with a
[registry](objects.md#registry-of-the-tuning-values), for a file `d:\tweak.txt` that no run
has opened: 67 floats for how Harry moves, swims and rides the raft and how the camera
follows him, and three switches. `tools/tweaks.py` lists them with their addresses and the
values in the program.

| Name | Value | |
|---|---|---|
| `_maxGroundSpeed`, `_maxAirSpeed` | 22 | running, and moving in the air |
| `_maxSneakSpeed` | 7 | |
| `_superRunMaxSpeed`, `_maxRollSpeed` | 50, 27 | |
| `_jumpHeight`, `_superJumpHeight` | 7.2, 4 | |
| `_fallingDamageTime` | 2 | named for how long a fall may last before it hurts; not yet seen in play |
| `_camFollowRad` | 22 | how far behind Harry the camera follows |

## Cheats

The cheats are rows of buttons on the title screen. Each button pressed adds a letter
to a buffer of ten at 0x00469044: the d-pad `u`, `d`, `l`, `r`, the face buttons the
PlayStation's letters, Y `t`, A `x`, X `s`, B `c`. A hash of the letters is compared with
fixed values; a match sets its byte, plays `successful_cheat` and lets the title screen show
it. The 13 bytes begin at 0x00469050:

| Byte | Cheat |
|---|---|
| +0, +1, +7 | Harry dressed as Nicole, as a native, as Harry of 1982; each clears the other two |
| +2, +3 | no gravity, low gravity, for objects |
| +4, +5, +6 | slow, very slow and fast motion |
| +8, +9 | Pitfall! and Pitfall II in the main menu |
| +10, +11, +12 | stink bombs, a bottomless canteen, hyperpunch |

The order is that of the GameCube's memory tables in the community's ptle-tools; the
code agrees with it in which bytes each one clears. Nicole (US disc) and the native
(German disc) appear in `a05` when their byte is set before the level loads.
