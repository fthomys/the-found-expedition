# Game notes: Pitfall: The Lost Expedition (Xbox)

What is known about the game's files, executables and data. Everything
here was read from the discs; a guess is marked as one. Addresses are the
German version's unless a line says otherwise.

A finding goes in once, in the section it belongs to, and is corrected
there when it turns out wrong. Not here: what our code does, test runs and
dates.

## The three discs

| | Germany | Europe | USA |
|---|---|---|---|
| `default.xbe` sha256 | `c57fc7b8...` | `bea812a3...` | `5ae66682...` |
| Built (UTC) | 2003-12-17 01:11 | 2003-12-04 13:08 | 2003-12-04 12:35 |
| Certificate version | 4 | 2 | 1 |
| Region | Rest of World | Rest of World | North America |
| Build folder | `pit_xbox_console_release_final_pal` | the same | `pit_xbox_console_release_final` |
| Entry point | 0x0016173B | 0x00163E3B | 0x00163E3B |
| Kernel imports at | 0x00401B20 | 0x004046C0 | 0x004046C0 |

The full hashes are in `config/<version>.json`. The title ID is
0x41560018 on all three, and so are the 160 kernel imports and the XDK
(1.0.5659). Europe and USA have the same section layout, so an address of
one is usually valid in the other; the German program is about 11 KiB
smaller and its addresses differ.

Each disc holds 21 files with the same names. These are identical:

| Files | Same on |
|---|---|
| `audiostr.xwb`, `audiostr.xsb`, `dsstdfx.bin` | all three |
| `animatio`, `audiostr`, `binaries`, `characte`, `fonts`, `levels`, `models`, `particle`, `scripts`, `sounds` (`.arc`) | Europe and USA |
| `datasets`, `movies`, `quickdat`, `samples`, `shaders`, `textures` (`.arc`), `index.ind` | none |

## What it is made of

| Part | Evidence |
|---|---|
| EOR Engine v2.2, Edge of Reality's own | string `EOR Engine v2.2 built 07:27:43 Dec 16 2003`, sources under `c:\eor\src2` |
| Havok 1.8 physics | `E:\test\hk18\code\hk18\havok\source\hkdynamics\world\world.cpp` |
| qhull, convex hulls for Havok | its error messages |
| an Atari 2600 emulator | `.\emulator\Console.cpp`, `Control.cpp`, `M6532.cpp`, `TIA.cpp`; presumably for the old Pitfall games among the extras |
| Direct3D 8, XGraphics, DirectSound, XMV, XAPI of XDK 5659 | library table of the XBE, each in a section of its own except XAPI |
| the shader assembler of XGraphics | its messages in `XGRPH` |

There is no C++ class information: `tools.rtti` finds four type
descriptors and no vtable that points to one.

## Sections

| Section | Address | Size | What |
|---|---|---|---|
| `.text` | 0x00011000 | 0x352F40 | game, engine, Havok, qhull, C runtime |
| `D3D` | 0x00363F40 | 0x23434 | Direct3D |
| `XGRPH` | 0x00387380 | 0x24220 | XGraphics |
| `DSOUND` | 0x003AB5A0 | 0x2636C | DirectSound; from 0x003BCFF0 on 83 KiB of tables, no code |
| `XMV` | 0x003D1920 | 0x282CC | video decoder with its Huffman tables |
| `XPP` | 0x003F9C00 | 0x7F1C | controllers and memory cards over USB |
| `.rdata` | 0x00401B20 | 0x4A390 | constants, vtables, kernel import table at its start |
| `.data` | 0x0044BEC0 | 0x3CAE0 | variables |
| `DOLBY` | 0x004889A0 | 0x7180 | program for the sound chip's DSP, not x86 |

## Archives

### `index.ind`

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
zlib) of the name in capital letters without an extension. Checked with
the four names in `movies.arc`.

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

### `movies.arc`

u32 entry count twice, then per entry u32 name hash, u32 offset, u32
size, the name ended by a zero byte, and the file time (u64, Windows
`FILETIME`). Offsets are multiples of 2048.

| Film | Germany, Europe | USA |
|---|---|---|
| `start_screen` | 640x448, 9.5 MiB | 640x448, 13.4 MiB |
| `attract` | 640x448, 24.1 MiB | 640x480, 37.2 MiB |
| `eor_logo` | 640x448, 7.3 MiB | 640x448, 8.5 MiB |
| `atvi_logo` | 640x480, 2.8 MiB | the same size |

They are XMV version 4 (`xobX` at byte 12) and decoded by the game's own
copy of Microsoft's XMV library.

### Sound

`audiostr.xwb` is a wave bank (`WBND`, version 2) with 68 streams, the
`AudioStreams` of the index; `audiostr.xsb` (`SDBK`) is its sound bank.
`dsstdfx.bin` is the standard effects image for the sound chip's DSP.

## Paths the program names

| Path | Use |
|---|---|
| `d:\audiostr.xwb`, `d:\dsstdfx.bin`, `index.ind` | data on the disc |
| `d:\tweak.txt` | not on the disc, likely a developers' file |
| `t:\$u\`, `T:\$C\`, `U:`, `SaveMeta.xbx`, `SaveImage.xbx`, `\save.dat` | saved games |
| `y:\xboxdash.xbe`, `y:\XODash\xonlinedash.xbe`, `d:\dashupdate.xbe` | the console's dashboard |
