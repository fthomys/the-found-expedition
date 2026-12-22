# The discs

| | Germany | France | Europe | USA |
|---|---|---|---|---|
| `default.xbe` sha256 | `c57fc7b8...` | `63d0d762...` | `bea812a3...` | `5ae66682...` |
| Built (UTC) | 2003-12-17 01:11 | 2003-12-17 00:36 | 2003-12-04 13:08 | 2003-12-04 12:35 |
| Certificate version | 4 | 3 | 2 | 1 |
| Region | Rest of World | Rest of World | Rest of World | North America |
| Build folder | `pit_xbox_console_release_final_pal` | the same | the same | `pit_xbox_console_release_final` |

The full hashes are in `config/<version>.json`. The title ID is
0x41560018 on all four, and so are the 160 kernel imports and the XDK
(1.0.5659). Europe and USA have the same section layout, so an address of
one is usually valid in the other; the German program is about 11 KiB
smaller and its addresses differ. France is Germany's program with other
texts: its code is at the same addresses, and
[its variables 0x20 later](addresses.md).

Each disc holds 21 files with the same names. These are identical:

| Files | Same on |
|---|---|
| `audiostr.xwb`, `audiostr.xsb`, `dsstdfx.bin` | all four |
| `animatio`, `audiostr`, `binaries`, `characte`, `fonts`, `levels`, `models`, `particle`, `scripts`, `sounds` (`.arc`) | Europe and USA, and in another form Germany and France |
| `datasets`, `movies`, `quickdat`, `samples`, `shaders`, `textures` (`.arc`), `index.ind` | none |

## Copies

The XBE holds a SHA-1 of each section, made when it was signed, and that of `.text` shows
whether somebody changed the program since. All copies seen so far were changed by the tool
that made them:

| Change | Seen in |
|---|---|
| a byte in the XDK's question for a pressed disc (0x00163009) | every copy but one |
| the kinds of disc the certificate names, and the XDK's function for the sector size, 0x0016292B on that disc | one American copy from 2006, `also_sha256` in `config/usa.json` |

The hashes above are those of the first kind. For recognising a disc that byte and the kinds of
disc do not count (`runtime/xbe_form.c`), so an untouched copy has the same hash. We change
nothing on any of them. An untouched one needs no change either: these discs name the media
0x202, and with that the question is answered before the drive is asked.

## Language

Each disc has one language: German on the German one, French on the French, English on the
other two. The program never asks the console for its language (setting 7); it reads
only settings 0x08, 0x09, 0x0A, 0x11, 0x103, 0xFF and 0xFFFF. The texts are in
the dataset `bootstrap`, in UTF-16.

`datasets.arc` of the German disc has gaps between its entries with leftovers
of a French version, among them 627 KB of its texts at 0x03425ED9. Nothing
points there.

## TV standard

The word at 0x00408F30 is 1 on the European
discs and 0 on the American one. 1 asks for 640x480 at 50 Hz, 0 at 60 Hz,
and the frame time follows it. A console that reports the other standard
has no matching row in the mode table and `CreateDevice` fails.

## Paths the program names

| Path | Use |
|---|---|
| `d:\audiostr.xwb`, `d:\dsstdfx.bin`, `index.ind` | data on the disc |
| `d:\tweak.txt` | not on the disc: the developers' [tuning values](tuning.md) |
| `t:\$u\`, `T:\$C\`, `U:`, `SaveMeta.xbx`, `SaveImage.xbx`, `\save.dat` | saved games |
| `y:\xboxdash.xbe`, `y:\XODash\xonlinedash.xbe`, `d:\dashupdate.xbe` | the console's dashboard |
