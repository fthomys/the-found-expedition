# Saved games

All four places of the save page are in one file on the hard disk,
`save.dat` in a folder of `U:` (`UDATA\41560018\`) that XAPI names after
the saved game's title.

| Offset | Content |
|---|---|
| 0x00000 | u32 CRC-32 over the first 0x60400 bytes, with this word as 0 |
| 0x00004 | u32 CRC-32 of the program's version text; another one counts as damaged |
| 0x00400 | four places of 0x18000 bytes |
| 0x60400 | 20 bytes of signature by the XDK (`XCalculateSignature`): HMAC-SHA1 over everything before it, with a key of the console's kernel. Then the file ends |

| | Germany | France | Europe, USA |
|---|---|---|---|
| Version text | `1.0.12.16-1` | the same | `1.0.12.4-1` |
| Title | Spielstand | Partie sauvegardée | Saved Game |
| Folder | `0C3AAFB99598` | `54DB679047B9` | `3E6C4D5C8AFF` |

Only the version text keeps a save from the other versions. With
that word, the checksum and the signature made again, a place loads on all
four.

The percent comes from a function (0x000C0500) of the object that counts what is done. It
returns 0 to 1 as a float, times 100 and cut off. It can be one more right after
loading than in the saved game, and saving again writes that.

## A place

| Offset | Content |
|---|---|
| 0x000 | u32 hours, minutes and seconds played |
| 0x00C | u32 percent done |
| 0x010 | u32 145 and u32 how many of them are found; the page shows 138 instead of 145 |
| 0x018 | u32 18 and u32 how many idols are found |
| 0x020 | u8 1 if the place is empty |
| 0x400 | u32 count, then the first list |

The first list has 12 bytes per entry, ascending by name: u32 hash of the
name, u32 hash of the type (`ESGVInt` 0xD6AD6E9D or `ESGVFloat` 0x3C988052),
the value. It grows with the game: 198 entries in the second minute, 995 after
two hours.

The second list follows at once: the byte 0x0B, u32 count, then the entries,
ascending by name:

| Content | Size |
|---|---|
| hash of the name | 4 |
| kind, a letter as in the table of script functions | 1 |
| 0 | 2 |
| 1 | 4 |
| value | 4 for `i`, `f` and `r`, 12 for `v`, 64 for `m` |
| 0x900DBEEF | 4 |

Then, for `i`, `r`, `v` and `m`, u32 count and that many blank entries, whose
name is 0xFFFFFFFF and which lack the 0x900DBEEF. One last 0x900DBEEF ends the
place. Used and blank together there is room for 532 `i` and `f`, 50 `r`, 50
`v` and 10 `m`. The names are not spelled out on the disc.

| Name | List | Value |
|---|---|---|
| 0x9C4B2A1C | first | the level the place continues in, as the hash of its name |
| 0x174CD628 | second, `r` | another level, probably the one before |
| 0x95943448 | first, float | seconds played when the level was entered. A loaded game counts on from here, so it shows less time than the page did |

## The PlayStation 2 version's saves

Seen so far are those of the European disc, SLES-51688. They are in the
memory card's folder `BESLES-51688Pitfall`:

| File | Content |
|---|---|
| `PitfallSave1`, `PitfallSave2` | 0x60400 bytes each, the same as `save.dat` without the signature. The version text is `1.0.12.16-1`, as on the German Xbox disc |
| `Pitfall` | u32, 1 in all saves seen; presumably which of the two is the newer one |
| `icon.sys`, `*.ico` | what the console's browser shows |

With a signature they load on the German version as they are, and on the other
two with their version word. The game writes such a place again with every
value it had.

PCSX2 keeps a card as a folder with these files in it, or as an image. The
image starts with `Sony PS2 Memory Card Format` and has 16 bytes of check data
after each page of 512.
