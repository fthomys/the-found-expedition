# Saved games

The user folder holds a file for each of the game's four places, shared by all
discs:

| In the user folder | What |
|---|---|
| `Saved games/1 - Crash Site - 12 % - 0h42 - 2026-12-20.sav` | a place. The number at the start says which one, the rest of the name is for people |
| `Saved games/Backups/` | what was replaced, with the time in front, the newest 100 |
| `Console/` | what the game expects on the console's hard disk, its `save.dat` among it |

The game still reads and writes its own `save.dat`
([saved-games.md](../game-notes/saved-games.md)). It is made from the files before
the game starts, with the version text of the disc that is played. After the
game wrote it, every place that changed goes into its file. The new file is
complete before the old one is copied to the backups and replaced.

Earlier builds kept the console's layout loose in the user folder. The first
start takes the saved games over from there and leaves those files as they are.

## A `.sav` file

A `.sav` file is little-endian:

| Offset | Content |
|---|---|
| 0x00 | `TFESAVE1` |
| 0x08 | u32 size of this header, 256 |
| 0x0C | u32 size of the place, whose zeros at the end are left out |
| 0x10 | u32 CRC-32 of the place |
| 0x14 | u32 hash of the level's name |
| 0x18 | u64 when it was saved, in nanoseconds since 1970 (UTC) |
| 0x20 | title of the level, UTF-8 |
| 0x100 | the place as it is in `save.dat` |

## Importing

The chosen file is only read. `runtime/saves.c` goes by its content, not by its
name:

| File | From |
|---|---|
| `save.dat` | an Xbox |
| `PitfallSave1`, `PitfallSave2` | a PlayStation 2, or a folder that PCSX2 uses as a memory card |
| memory card image, such as `Mcd001.ps2` | PCSX2 |
| `.psu` | a folder copied from a PlayStation 2's memory card |
| `.sav` | this program |

A saved game of one version of the disc goes on in the others.
