# Archives

The levels and menus in `quickdat.arc` are in [menus.md](menus.md), textures in
[textures.md](textures.md).

## `index.ind`

The directory of all `.arc` files. Little-endian.

| Offset | Content |
|---|---|
| 0 | u32 `n` = 32, two per category |
| 4 | u32 offsets: name and table of each category, and the file size at the end |

A category's table:

| Content | Size |
|---|---|
| u32 `count` | 4 |
| u32 name hashes, ascending | 4 x `count` |
| u32 offset and u32 size in the archive, per entry in the same order | 8 x `count` |

The hash is the usual CRC-32 (polynomial 0x04C11DB7, reflected, as in
zlib) of the name in capital letters without an extension. The `.arc` files
name their entries ([below](#the-arc-files)), and most names are spelled out
elsewhere on the disc too; `tools/resource_names.py` finds those by hashing
every word.

| Category | Entries | | Category | Entries |
|---|---|---|---|---|
| Levels | 90 | | Shaders | 2404 |
| QuickDatas | 72 | | Textures | 1700 |
| Characters | 268 | | Sounds | 1813 |
| Models | 1797 | | Binaries | 3 |
| Animations | 1518 | | Samples | 2084 |
| Fonts | 2 | | AudioStreams | 68 |
| Movies | 4 | | Scripts | 3584 |
| ParticleTypes | 650 | | Datasets | 266 |

## The `.arc` files

Each `.arc` names its entries itself, in a directory found through the u32 at
offset 0 (at the end of the file, except in `movies.arc`):

| Content | Size |
|---|---|
| u32 `count` | 4 |
| u32 hash, u32 offset, u32 size, the name ended by a zero byte, u64 file time (Windows `FILETIME`), per entry | 21 + name |

A name can be newer than its hash: 1628 of the 1700 textures and 62 of the 90
levels match theirs, all 72 QuickDatas, 1 of the 68 AudioStreams.

## `datasets.arc`

A dataset holds copies of what one level or screen needs, so that it loads in
one read. After a header of 13 bytes (byte 9: the number of sections) and the
name come the sections, each its name, a u32 count and per entry u32 hash, u32
size, u32 length of zeros, the zeros, then the data. The zeros put sounds on
64 bytes.

On the Xbox the u32 at offset 0 says where the rest of a level's dataset
starts: the section `Samples` stays as it is, everything after it is
compressed with Deflate, in pieces of a u32 length and a zip entry each
(`PK\3\4`, method 8). Unpacked, a level's sections are those of the PC version.

## `movies.arc`

u32 entry count twice, then per entry u32 name hash, u32 offset, u32
size, the name ended by a zero byte, and the file time (u64, Windows
`FILETIME`). Offsets are multiples of 2048.

| Film | Germany, France, Europe | USA |
|---|---|---|
| `start_screen` | 640x448, 9.5 MiB | 640x448, 13.4 MiB |
| `attract` | 640x448, 24.1 MiB | 640x480, 37.2 MiB |
| `eor_logo` | 640x448, 7.3 MiB | 640x448, 8.5 MiB |
| `atvi_logo` | 640x480, 2.8 MiB | the same size |

They are XMV version 4 (`xobX` at byte 12) and decoded by the game's own
copy of Microsoft's XMV library.
