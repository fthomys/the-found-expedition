---
name: visit
description: Opens the game in a window at a level for the owner to look at something there, gives Harry things such as the torch or TNT, heals him, sends him to another level and keeps frames of draws. Use when the owner asks to be taken somewhere in the game or to be given something, in English or German, such as "bring mich zu a55", "port mich in die Höhle", "gib mir die Fackel", "gib mir TNT", "heil mich", "take me to c09", "open the game at", "give me the torch".
---

# Visit

The game opens in a window on the owner's screen. Tests never do that; this is the
exception, and only because the owner asked for it.

## 1. Which level

```
python tools/level_info.py                          # name and title of every level
python tools/level_info.py --with scorpion bats     # by what its data names
python tools/level_info.py a63 --words              # instances, effectors, breakables
```

The tools take the disc the owner plays, from `disc` in their `settings.ini`, else the
first one in `orig/`; a version named first, such as `usa a63`, takes another. A title such
as "0-Characters" is a test room of the developers. Offer two or three candidates when the
owner only describes the place.

## 2. Open it

Start it in the background, it waits until the window is closed:

```
python tools/visit.py c09 --give torch --record
```

`--pack Remaster` takes a texture pack from the player's folder along, for a visit about
textures or for screenshots; F9 switches it off and on.

When it prints `ready`, tell the owner where they are and what is in Harry's inventory.
`--record` keeps each second's draws in `build/runs/visit/batches.txt` and is cheap; leave
it on when a fault is the reason for the visit.

## 3. While it runs

```
python tools/call.py CALL ...
python tools/call.py --keep NAME     # when the owner writes "jetzt"
```

| What | Call |
|---|---|
| a thing into the inventory | `HarryAddInventoryItem:torch`; also `canteen`, `gasmask`, `grenade`, `pickaxe`, `raft`, `shield`, `sling`, `tnt` |
| into his hand, or put away | `HarryQueueInventoryItem:torch`, `HarryQueueInventoryItem:emptyhands` |
| full health | `GetHarryMaxHealth`, then `SetHarryCurHealth:` with that number |
| another level | `LoadLevel:c09`, then wait for its `[LEVEL]` line in `build/runs/visit/run.log` |
| damage an instance | `DamageInstance:StClair01:100`, names from `level_info.py LEVEL --words`, with `_` for a space |
| Harry to a place in the level | `GetHarryPointer`, then `ResetCharacterPosition:POINTER:X/Y/Z` |

More functions: `python tools/script_functions.py germany Harry`, with the disc played.

## Limits

- A place in a level is three numbers and has no name. Read them from a beast that stands
  there (`docs/game-notes/objects.md`), `FindInstance:NAME` says where it is in memory; do not
  guess them.
- A torch given without a player is held but not lit; the owner takes it out.
- It is a copy of the program and the library that runs, so both can be built meanwhile. What
  is built then is not in the game that is open.
- Most of the developers' test rooms have no known name. The hash works in its place, for
  `visit.py` and for `LoadLevel:`; `level_info.py` lists them. `0-jason` does not load.
- The game ends when the owner closes it. Do not stop it for them.
- Saved games go to `build/runs/visit-user`. The owner's `settings.ini` is copied there and
  only read.
