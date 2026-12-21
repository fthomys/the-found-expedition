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

## Start-up

| Step | Function | What happens |
|---|---|---|
| 1 | 0x0016173B | entry point; starts the main thread at 0x00163E85 (XAPI) with the C runtime's 0x001616C7 |
| 2 | 0x002C9A40 | `main`: makes the engine objects, starts the game thread |
| 3 | 0x002A3E60 | the main thread sleeps for good (`SleepEx(INFINITE)`) |
| 4 | 0x0030CF90 | start routine of every engine thread: calls the object's second virtual method |
| 5 | 0x002C3910 | game thread: `Init`, then `Run` if that worked, then `Shutdown` (virtual methods +0x48, +0x4C, +0x50) |
| 6 | 0x00277B90 | engine `Init`: takes 40 MiB of contiguous memory, then graphics, files, sound and the rest; any of them failing ends the game without a message |
| 7 | 0x00277300 | end of each frame in `Run` |

Two functions lead to the main menu, each from one numbered state to the next.
0x000C6080 (Europe, USA: 0x000C6020) keeps its state at +0x64, the next one at
+0x68 and the time spent in it at +0x6C:

| State | What happens |
|---|---|
| 0x16 to 0x19 | legal notice: its pictures are loaded, 0.3 s, 5.5 s, 0.3 s |
| 0x1A, 0x1B | film `atvi_logo` |
| 0x1C, 0x1D | film `eor_logo` |
| 0x1E to 0x27 | gives the pictures back, loads what every menu needs |
| 0x28 | done, the title screen takes over |

0x0006C200 (0x0006C1A0) is the title screen, with its state at +0x0C and the next
one at +0x10:

| State | What happens |
|---|---|
| 0 | loads |
| 1, 2 | film `attract`, and its end when a button is pressed |
| 3, 4 | the title; after a while without a button state 5 leads back to the film |
| 6, 7 | the main menu |

## Threads

| Start | Job |
|---|---|
| 0x002C3910 | the game |
| 0x002E4770 | sends the frame to Direct3D |
| 0x002B1570 | loader, takes requests from a queue at +0x48 |
| 0x002C99E0, 0x002C2910 | wait on queues of their own; the first one uses DirectSound |
| 0x00347E2D | the XDK's multimedia timers (`timeSetEvent`) |

An engine function that needs the loader asks 0x0030D0F0 whether it runs on
it already. That compares the id the kernel returned when the thread was
made with the one in the thread object (`fs:[0x28]`, +0x12C).

The main loop may be two frames ahead of the GPU. A semaphore at +0x0C of
the application object (0x0047D170) starts with two credits; a callback the
GPU triggers at the end of a frame (0x002E42D0) returns one.

## Direct3D

The device is the static object 0x00384B90, its address is in 0x00384B88
(Europe and USA: 0x00387728).

| Offset | Meaning |
|---|---|
| +0x00, +0x04 | write position in the pushbuffer and where it has to wrap |
| +0x2C | number of the last fence sent |
| +0x30 | address of the semaphore the GPU reports finished fences in |

| Address | What |
|---|---|
| 0x00364600 | `CreateDevice`; 0x00370330 does the work |
| 0x0036B930 | makes the pushbuffer, right after the semaphore |
| 0x0036BF20 | waits for a fence |
| 0x0036BC50 | `InsertCallback` |
| 0x0036F450 | picks the display mode from the table at 0x00382C30 (185 rows of 12 bytes: flags, width, height, mode) |
| 0x00372040 | graphics interrupt, 0x00372560 runs the software methods |
| 0x003846D8 | cached answer of the kernel about cable, TV standard and refresh rate |

A software method is a `NO_OPERATION` with a value in the pushbuffer; the
GPU stops and interrupts. The low five bits choose the job:

| Value | Job |
|---|---|
| 1 | show the next picture |
| 5 | wake a thread that waits for a fence |
| 6, 7 | callback: function in register 0x401A88, context in 0x40186C |
| 9 | write register: offset in 0x401A88, value in 0x40186C |

### A frame

Surfaces as the GPU is told them (physical addresses, the same in all three
versions up to the first level; the last three seen in the US version):

| Address | What |
|---|---|
| 0x00104000 | the scene, 640x480 in 32 bits; scenes with black bars clip it to 640x448 from line 16 |
| 0x00488000 | its depth buffer, 24 bits and stencil |
| 0x00230000, 0x0035C000 | back buffers; one triangle copies the scene into them |
| 0x01A0A000 | shadow texture, 64x64, swizzled: white where the figure is |

- A frame of the first level has about 650 batches and 37,000 vertices,
  nearly all strips.
- Everything from the logos to the first level goes through vertex
  programs and register combiners (one or two stages). The fixed vertex
  pipeline, fog, stencil, anti-aliasing and visibility tests were not used.
- Textures there: DXT1, DXT3, 8-bit palette, L8, and 32 bits for surfaces.
- A vertex stream with stride 0 gives all vertices the same value. Colours
  arrive that way; read as missing, the glow of fire and hands disappears.
- D3D clears a swizzled texture by calling it linear for that moment
  (surface format type 1 instead of 2) with the size bits still set.

The vertex programs it draws with are in no file of the disc, neither compiled nor as text.
They appear in memory when a level is drawn for the first time. `.data` of `default.xbe` has
30 compiled ones (a word with 0x2078 and the number of instructions above it, then 16 bytes
each), of which up to the first level a single one is used.

The programs read these rows of constants (Direct3D's numbers; the chip
counts 96 more):

| Rows | What |
|---|---|
| c20 to c23 | from 0..1 across the picture to pixels: 640 wide, 448 high from line 16 |
| c24 to c27 | projection; c25.y / c24.x is the width of the picture over its height |
| c32 to c35, c36 to c39 | view and projection together, view alone |
| c44 to c46 and on | world or bones, three rows each |

Programs that read c20 draw on the screen itself: texts, fades, black bars and
the copy of the scene. The display (health and so on) is 3D, drawn last into the
same surface by a camera with the shape 640/448.

With the canteen in Harry's hand the display adds five glass cubes and a gold bar under
them. The bar is a model on four bones (c44 to c55, weights in v1) whose first bone lies
in the middle of the screen: where it is drawn shows only in its vertices.

### Drawing a frame

The main loop asks the graphics object for a draw context, lets the screen that
runs draw into it and ends it:

| Germany | Europe, USA | What |
|---|---|---|
| 0x000C7420 | 0x000C73C0 | draws a frame of the main loop |
| 0x002C3DE0 | 0x002C64E0 | begins a frame, virtual method +0x38 of the graphics object (vtable 0x0043A488 in Germany); its argument says where to draw, 0 for the screen, and it returns the context |
| 0x002C4540 | 0x002C6C40 | ends the frame of a context, virtual method +0x3C; only a context that draws to the screen goes on to be shown |

The context keeps where it draws at +0x18. With 1 the game draws a whole frame
into a texture and shows it again in the following frames, twice as large: at
the start of a level and when the pause notebook opens. What is added to such a
frame comes back with it.

### Text on the screen

The menus and the title screen write through one font function. The title
screen keeps the menu font (hash 0x87764092, from the fonts manager) at +0xCC
from its constructor to its destructor. Its draw function, slot +0xC of its
vtable, draws the title or the main menu into the frame's draw context, its one
argument.

| Germany | Europe, USA | What |
|---|---|---|
| 0x002AE2E0 | 0x002B09E0 | draws a string; `this` is the font, then the context, the text, 1 for UTF-16, x, y, horizontal alignment (2: centred), vertical alignment (1: y is the bottom) and 0; takes its 32 bytes off the stack |
| 0x002AD6E0 | 0x002AFDE0 | sets the size (menus use 11 to 17), the screen's height over its width as a float, and 1 |
| 0x002AD8D0 | 0x002AFFD0 | binds the font's page again in a context |
| 0x002AE060 | 0x002B0760 | measures a string: where to put its width and height (0 to 1), the text, 1, 0 |
| 0x0006C8C0 | 0x0006C860 | the title screen's draw function |
| 0x0047DA80 | 0x00480F60 | holds the graphics object, with the screen's width at +0x0C and height at +0x10 |
| 0x0047DC28 | 0x00481108 | the fonts manager |
| 0x00283C20 | 0x00286320 | hands out a resource of a manager by the hash of its name; `this` is the manager, then the hash, 0 and 0 |

Taking the menu font from the manager in the first second, before the title
screen has taken it, makes another of the game's threads call the addresses 0
and 0xD2 shortly after.

x counts the 640 columns and y the 448 lines from line 16, both from 0 to 1.
The colour is four floats at font +0x5C, the last one alpha; the size is at
+0x50 to +0x58. The game's light writing on the title screen is
(0.76, 0.70, 0.55, 1), Germany 0x0045D0D0, drawn over four dark copies moved
to the four sides (0x00030960).

### Camera and shape of the screen

| Germany | Europe, USA | What |
|---|---|---|
| 0x002AEB10 | 0x002B1210 | returns width over height of the screen, 1.31 on the American disc and 1.38 on the European ones; virtual method +0x7C of the graphics object |
| 0x0028A120 | 0x0028C820 | sets a camera's projection: vertical angle in degrees, width over height, near, far; virtual method +0x24 |
| 0x0029BEA0 | 0x0029E5A0 | the same method of the plain camera class, which keeps only the matrix (+0x170); the notebook calls it every frame with a fixed 1.31 on every disc |
| 0x00289FD0 | 0x0028C6D0 | draws with a camera from now on; virtual method +0x04 |
| 0x0029B0F0 | 0x0029D7F0 | the main camera hands its angle (+0x5D58) and shape (+0x5D5C) to the method above |
| 0x0005D190 | 0x0005D190 | scenes with black bars: the shape moves to 16:9, the bars cover what is left |
| 0x0029BE60 | 0x0029E560 | works out a camera's level-of-detail scale s = tan(angle / 2) / tan 25 degrees from the projection's 1 / tan(angle / 2) at +0x184, and keeps s squared at +0x210 and 1 / s at +0x214; found by the constant 1 / tan 25 degrees, 2.1445, the only use of it besides the next |
| 0x0029C610 | 0x0029ED10 | the same after setting the projection |

The game swaps characters, plants and platforms for simpler models by their distance
times that scale. With s at 0.35 times its value, `a05` draws 1611 batches a frame
instead of 1223.

A camera keeps its values behind the pointer at +0x220: angle +0x38, shape
+0x3C, near +0x40, far +0x44. The main one is 0x10 into the object whose address
is at 0x0046D180 (Europe and USA). 1.31 instead of 640/448 makes up for the TV,
which shows 640 pixels narrower than square ones. The game has no wide mode of
its own: it asks the console for its video flags only to see whether 480p is on.

### Films

The game has a film class of its own (methods from 0x002EBB00 on). Per
frame 0x002EC000 asks the XDK's decoder (0x003D2702) for the next picture,
which goes into a 32-bit surface, and 0x002E5E80 copies that into the back
buffer with `CopyRects` (0x003660D0). `CopyRects` uses the GPU's 2D blitter:

| Subchannel | Class | Methods |
|---|---|---|
| 3 | 0x62, two surfaces | 0x300 format, 0x304 pitches (source low, target high), 0x308 source, 0x30C target |
| 2 | 0x9F, image blit | 0x300 source point, 0x304 target point, 0x308 size, which starts the copy |

The XDK's own player, which would use the video overlay, is in the program
but never called.

## Language

Each disc has one language: German on the German one, English on the other
two. The program never asks the console for its language (setting 7); it reads
only settings 0x08, 0x09, 0x0A, 0x11, 0x103, 0xFF and 0xFFFF. The texts are in
the dataset `bootstrap`, in UTF-16.

`datasets.arc` of the German disc has gaps between its entries with leftovers
of a French version, among them 627 KB of its texts at 0x03425ED9. Nothing
points there.

## TV standard

The word at 0x00408F30 (Europe and USA: 0x0040BAD0) is 1 on the European
discs and 0 on the American one. 1 asks for 640x480 at 50 Hz, 0 at 60 Hz,
and the frame time follows it. A console that reports the other standard
has no matching row in the mode table and `CreateDevice` fails.

## Frame time

The game aims at 60 frames a second, 50 on the European discs, and scales
its movement by the time a frame took: 746 instructions read it from
0x00462190. The end of each frame (0x00277300, Europe and USA 0x00279A00) works it
out. Its timer runs on `KeTickCount`, so it measures whole milliseconds. It keeps
the measurement at esp+0xC and in edi and passes it to the function below; after that
it limits it by the shortest frame time, takes the mean, and writes 1 / time + 0.5
to 0x00462194.

| Germany | Europe, USA | Meaning |
|---|---|---|
| 0x00277190 | 0x00279890 | counts the pictures of the screen in a frame from the measured time, its one argument; ecx is the application object |
| 0x00462190 | 0x00465488 | frame time in seconds, the mean of the last three measurements |
| 0x004751E0 | 0x004786C0 | shortest frame time, 1/50 or 1/60, set at 0x00277A53 (0x0027A153) when the device starts; shorter ones count as this, and longer ones count as 15 times this at most |
| 0x0046218C | pictures of the screen per frame, 1 to 15 |
| application object +0x05 | not 0: every frame counts as a fixed time instead of the measured one |

Above 50 or 60 frames a second the game runs too fast unless the shortest
frame time is lowered. Set to each frame's own time, measured to the nanosecond,
its clock, Harry's running and his jump keep their speed; checked up to 130
frames a second, the most a run without a window reached. Whole milliseconds are
too coarse for that: a frame of 4.2 ms measures 4 or 5, and one shorter than a
millisecond often 0. Whether Havok takes the same time or steps on its own is not known.

## Harry

What he does is one of 100 states. Their table starts at 0x00453D60 on the American disc,
48 bytes each: number, name, animation, and at +0x10 the function that runs in every frame.

| State | Every frame | Europe, USA | What |
|---|---|---|---|
| 0x08 `walkrun` | 0x0009DA20 | 0x0009D9C0 | walking and running; 0x0009AA10 (0x0009A9B0) does the work |
| 0x0C `quickturn` | | | never used, its function is empty |
| 0x24 `idleturn` | 0x0009C900 | 0x0009C8A0 | turns on the spot before he starts walking |

| In his object | What |
|---|---|
| +0x1D0 | where he stands, x, y and z |
| +0x320 | where his body is, x, y and z; z (+0x328) rises when he jumps |
| +0x330, +0x334 | velocity |
| +0x33C, +0x340 | the direction he faces, and the one he shall face, in radians |
| +0x344 | speed |
| +0x3DC | state, 16 bits |
| +0x440, +0x44C | the camera's directions to its side and backwards, x and y |
| +0xB80, +0xB84 | the stick, forwards and sideways |

He does not turn at once, because two values follow the stick with a delay: the direction
with 12 a second (0x00084710, Europe and USA 0x000846B0) and the velocity with 4 a second.
From full speed he slides on for about a quarter of a second. `_quickTurnScale` is read from
his values but used nowhere.

His things are named in `InventoryItemNames` of the data set `ui`: `canteen`, `emptyhands`,
`gasmask`, `grenade`, `none`, `pickaxe`, `raft`, `shield`, `sling`, `tnt` and `torch`.

| Script function | What |
|---|---|
| `HarryAddInventoryItem(r)` | gives him a thing, named by the hash of its name; 1 when it worked |
| `HarryIsInInventory(r)` | 1 when he has it |
| `HarryQueueInventoryItem(s)` | puts it into his hand, named by its name |
| `SetTorchGlowRadius(f)` | how far the torch lights |

`a55` (Jungle Trail) has the scorpions, the bats, and a web that the torch burns
(`BWebTorchSensor01`).

A dark cave is dark because the game leaves out what the torch does not reach. With the
torch burning in `c09` (Crystal Cavern) a frame has 37 more draws: the pieces of cave around
Harry, drawn again with a vertex program that is used for nothing else. Its light is a 3D
texture of 16x16x16 in L8 on texture stage 3 (format word 0x44410039, stage program
0x00010001), whose coordinates the program makes from the world position:
`oT3 = (p * c10.w - c10.xyz) * 0.5 + 0.5`. c10 was (3.14, -5.65, -1.17, 0.0333), so the
texture covers 30 units each way around the torch. `HarryQueueInventoryItem` with
`emptyhands` puts the torch away, with `torch` takes it out again.

## Tuning values

At its start the game registers 70 of its values by name with a registry, for a file
`d:\tweak.txt` that no run has opened: 67 floats for how Harry moves, swims and rides
the raft and how the camera follows him, and three switches. `tools/tweaks.py` lists
them with their addresses and the values in the program.

| Germany | Europe, USA | What |
|---|---|---|
| 0x000971F0 | 0x00097190 | registers them all; each is `push kind; push name; push address; mov ecx, registry; call` |
| 0x002C0290 | 0x002C2990 | registers one: the address, the name and the kind (2 a float, 1 and 4 switches) as arguments; puts an entry of 12 bytes (+0 address, +4 name, +8 kind) into the list at registry +0x0C and counts it at +0x08 |
| 0x0047E458 | 0x00481938 | the registry; +0x14 the file's name |

Among them, in the program's values:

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
to a buffer of ten at 0x00469044 (Germany; Europe, USA 0x0046C344), the d-pad `u`,
`d`, `l`, `r`, the face buttons the PlayStation's letters: Y `t`, A `x`, X `s`, B `c`.
A hash of the letters is compared with fixed values; a match sets its byte, plays
`successful_cheat` and lets the title screen show it (0x00030960 in Germany draws
it while the byte before 0x00469068 is set and that float fades). The 13 bytes begin
at 0x00469050 (Europe, USA 0x0046C350):

| Byte | Cheat |
|---|---|
| +0, +1, +7 | Harry dressed as Nicole, as a native, as Harry of 1982; each clears the other two |
| +2, +3 | no gravity, low gravity, for objects |
| +4, +5, +6 | slow, very slow and fast motion |
| +8, +9 | Pitfall! and Pitfall II in the main menu |
| +10, +11, +12 | stink bombs, a bottomless canteen, hyperpunch |

0x00030900 sets all 13 to 0; 0x000C75B0, which has no direct caller, calls it.

The order is that of the GameCube's memory tables in the community's ptle-tools; the
code agrees with it in which bytes each one clears. Nicole (US disc) and the native
(German disc) appear in `a05` when their byte is set before the level loads.

## Scripts

The levels run on scripts (3,584 of them in `scripts.arc`). 953 functions
of the program are open to them, the same ones on every disc, in tables of
four words a row:

| Word | Content |
|---|---|
| 0 | name |
| 1 | parameters, one letter each, or `0` for none: `i` whole number, `f` float, `v` vector, `m` matrix, `s` text, `r` any resource, `p` an instance in the level, and one letter per kind of resource (`a` animation, `e` script, `h` shader, `o` sound, `t` particle type, `w` model) |
| 2 | kind of result in the same letters, or a space |
| 3 | address |

`tools/script_functions.py` lists them. A function gets the context of its
script: the index of the top cell is at +0x08 and the pointers to the cells
start at +0x20. A cell holds its virtual methods, a reference count and the
value at +0x08; a resource is the hash of its name. 0x002DE3D0 (Europe and
USA: 0x002E0AA0) takes the top cell off, and the cell below the arguments
receives the result.

| Function | Germany | Europe, USA | What |
|---|---|---|---|
| `LoadLevel(r)` | 0x000E0F10 | 0x000E3750 | asks the level manager (0x00460998 in the US version) for a level; ignored in the menus, before a game runs |
| `StartLevel(r)` | 0x000E0F50 | 0x000E3790 | calls the level manager's start (0x0014F190 in the US version) itself instead of asking for it |
| `GetCurLevel()` | 0x002D9E20 | 0x002DC4F0 | the hash of the running level's name, 0 in the menus: from the object at 0x0047D168 (Europe, USA 0x00480648) to the one at its +0x1C, there at +0x0C |
| `StartSaveUi()` | 0x000E2920 | 0x000E5160 | opens the page for saving: writes 5 to +0x28 of the interface object (pointer at 0x0046E520 in the US version) |

`KillHarry` is empty in the released game; `SetHarryCurHealth(0)` does it. Dying
takes about nine seconds, then Harry stands at the last safe place with full
health. The game has no camera in that time, so a `LoadLevel` then ends in a
null pointer. Health goes along from level to level.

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

### The `.arc` files

Each `.arc` names its entries itself, in a directory found through the u32 at
offset 0 (at the end of the file, except in `movies.arc`):

| Content | Size |
|---|---|
| u32 `count` | 4 |
| u32 hash, u32 offset, u32 size, the name ended by a zero byte, u64 file time (Windows `FILETIME`), per entry | 21 + name |

A name can be newer than its hash: 1628 of the 1700 textures and 62 of the 90
levels match theirs, all 72 QuickDatas, 1 of the 68 AudioStreams.

### Textures

A texture, in `textures.arc` and copied into the datasets, is `TXFL`, its
name ended by a zero byte, then 20 bytes:

| After the name | Content |
|---|---|
| 0 | u8 format: 0x8E DXT1, 0x90 DXT3, 0x8D 8-bit palette, 0x8C 32 bits |
| 1 | u8 bits per pixel |
| 2, 4 | u16 width, u16 height |
| 6 | 4 bytes, `02 20 00 01` with a palette |
| 10 | u32 flags: 0x10 compressed, 0x20 with mipmaps |
| 14 | u16 levels with the mipmaps |
| 16 | u32, 0 |

The pixels follow, then the mipmaps, and a palette texture's 256 colours of 4
bytes after them: red, green, blue, alpha. In memory, where the game draws from, red
and blue have changed places. That accounts for every byte of all 1700 entries on the US
disc: 926 DXT1, 746 palette, 18 DXT3 and 10 of 32 bits, none wider or higher
than 512. The rows go from the bottom of the picture to the top, palette and
32-bit pixels swizzled as the GPU reads them, and the game copies them to
memory unchanged: the hash of a first level in memory finds 127 of the textures
of the menus and `a05` by name. 28 entries have the same first level as another.
Between the discs, 1669 names are on all three. Europe and USA have them the same to
the byte; Germany differs in two, the font `font_pitfall_harry_s24_p0` and `water 01`.
The three legal screens carry the language in their names.

### `datasets.arc`

A dataset holds copies of what one level or screen needs, so that it loads in
one read. After a header of 13 bytes (byte 9: the number of sections) and the
name come the sections, each its name, a u32 count and per entry u32 hash, u32
size, u32 length of zeros, the zeros, then the data. The zeros put sounds on
64 bytes.

On the Xbox the u32 at offset 0 says where the rest of a level's dataset
starts: the section `Samples` stays as it is, everything after it is
compressed with Deflate, in pieces of a u32 length and a zip entry each
(`PK\3\4`, method 8). Unpacked, a level's sections are those of the PC version.

### `quickdat.arc`

Each entry is a set of named records, loaded to an address of its own (`ui` to
0x00500000), so its pointers are ready to use. `tools/quick_data.py` shows them.

| Offset | Content |
|---|---|
| 0x2C | the address the part from 0x30 on is loaded to |
| 0x30 | pointer to the source file's name, number of types |
| 0x38 | a row of five words per type: name, records, names of the records (0: they belong to others), number, size |

The menus are in `ui`. A page is a `UIDDMenuDef` (72 bytes): frame colours and
sizes first, +0x38 its picture (`UIMenuPageDataset`), +0x3C its items. An item is
three words: kind, name of its record, and 0, or 1 and 2 for variants of which one
is shown. Lists have their length in front.

| Kind | Record | Fields known |
|---|---|---|
| 2, text | `UIDDTextIconDef`, 76 bytes | +0x00 and +0x08 x and y from 0 to 1, +0x0C its command, +0x10 hash of the font, +0x14 kind of what it opens (1: a page, 7: a question) and +0x18 its name, +0x20 the text, +0x2C size |
| 3, slider | `UIDDSliderIconDef`, 76 bytes | x and y at +0x24 and +0x2C, font +0x40, text +0x44, size +0x48; the slider itself to the right of that by +0x00, its start value +0x18, its step +0x1C |
| 4, choice | `UIDDAdjustableIconDef`, 104 bytes | as the slider; +0x18 the list of texts to choose from, +0x1C the one "Default Values" sets |

The set `levels` has a `LevelDescription` (208 bytes) per level: +0x04 the hash
of its name, +0x44 its title as the player reads it, in the disc's language.
Texts are in a second part of the file, at the offset in +0x1C, which is loaded
behind the first one, whose size is at +0x08, at the next multiple of 8.

A text is a pointer to a pointer to UTF-16. `PauseTest` is a page without items on
blank paper that nothing opens. The main menu is `FrontEndMain`, the one in a
running game `PauseMain`.

A question is a `UIDDDialogMenuDef` (20 bytes): +0x00 x, +0x04 y, +0x08 width,
+0x0C its answers, +0x10 its text. An answer is its text and its command.
`QuitGame` is one. Commands are numbers, and one that the game does not know does
nothing:

| Command | What |
|---|---|
| 100 | no, close the question |
| 101, 115 | open the page, ask the question named in the record |
| 109 | leave the running game |
| 122 | "Default Values" |
| 126, 152 | new game, credits |
| 153, 154 | `main.emu_1` and `main.emu_2`, Pitfall and Pitfall II |

The options are `PauseOptions`, which the main menu and the pause menu both open,
`PauseOptionsControls`, `PauseOptionsVideo` and, with a type of its own,
`PauseOptionsAudio`. A slider's or a choice's value is in
a list of the game under the name of its record, with the kind as a digit before it
and `SliderValue` or `AdjustableValue` behind it, such as
`4video.hidehudAdjustableValue`. The same list holds progress (`a01ELevelVisited`).

| Germany | Europe, USA | What |
|---|---|---|
| 0x0028E050 | 0x00290750 | finds a type in a data set by its name; `this` is the set, which keeps its types at +0x14 |
| 0x0028E140 | 0x00290840 | finds a record by type and name; every menu goes through here |
| 0x00126050 | 0x00128820 | makes the items of a page |
| 0x000D7430 | 0x000D9C70 | carries out a command, its first argument |
| 0x00128270 | 0x0012AA40 | makes a choice ready; it keeps its record at +0x110 and the entry shown at +0x118 |
| 0x002ACA00, 0x002ACAA0 | 0x002AF100, 0x002AF1A0 | read and write a whole number in the list of values |
| 0x0047C620 | 0x0047FB00 | the menus' colours, four floats each with the alpha last; the first three are the dark ink, with the alpha 0.784 from 0x0045D0FC (Europe, USA 0x004603F4); filled by 0x0011E6F0 (0x00120ED0) |

### Button pictures

The hints show shaders with a texture of the same name each, 32x32 with a
palette. 80 are on every disc:

| Set | Names after the prefix |
|---|---|
| `button_xbx_` (shown) | `a`, `b`, `x`, `y`, `black`, `white`, `l`, `r` (the triggers), `start`, `dpad_` with `up`, `down`, `left`, `right`, and `analog_left_` and `analog_right_` with `none`, `up`, `down`, `left`, `right`, `updown`, `leftright` |
| `button_ps2_` | `x` (the cross), `circle`, `square`, `triangle`, `l1`, `r1`, `l2`, `r2`, `start`, and the same `dpad_` and `analog_` |
| `button_ngc_` | `a`, `b`, `x`, `y`, `z`, `l`, `r`, `start`, and the same `dpad_` and `analog_` |

All are drawn alike: a dark body whose streaks are in its transparency, a dark
line around it with a light rim inside, letters 13 rows high from row 9, two
pixels of 220 thick with a softer pixel of about 180 to the right and above and
a dim edge of about 55.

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

The console's sound setting is `XC_AUDIO`, setting 9 of
`ExQueryNonVolatileSetting`: in the low word 0 stereo, 1 mono, 2 surround;
the bits 0x30000 allow the encoded outputs. The game never asks for it.
DirectSound reads it once, when it starts. Told surround instead of stereo,
it puts the sounds on the same mix bins.

| Germany | Europe, USA | What |
|---|---|---|
| 0x0034C56E | 0x0034EC3E | XAPI's answer for the setting: mono with the RF adapter (3 in `HalBootSMCVideoMode`), no encoded output with the standard cable (6) |
| 0x003D10A0 | 0x003D3C40 | DirectSound keeps the answer here |
| 0x003BAB4D | 0x003BD6ED | refuses with 0x88780032 to switch the encoder on unless the setting has 0x30000 |
| 0x003D0D9C | 0x003D393C | DirectSound's nine default mix bin sets, each a count and a pointer to pairs of bin and volume |

The sets are 6, 8, 7, 9, 2, 10, 3; the same without 3; without 10 and 3;
6, 8, 7, 9, 10; 6, 8, 7, 9; 0 to 5; 0, 1, 4, 5; and 0, 1 twice. Of the 32
mix bins, these carry sound:

| Bin | What | Why |
|---|---|---|
| 0, 1 | front left, front right | the six-speaker set is 0 to 5; the menus play their music here |
| 2 | centre | in the six-speaker set, not in the four-speaker one |
| 3 | low frequencies | in the six-speaker set, not in the four-speaker one |
| 4, 5 | back left, back right | the four-speaker set is 0, 1, 4, 5 |
| 6, 7 | front left, front right of positioned sounds | the music, a stereo stream, plays on them in a level |
| 8, 9 | back left, back right of positioned sounds | paired with 6 and 7 in every positioned set |
| 10 | a send to an effect of the sound chip | in the positioned sets only; silent in every run so far, as the game sets no reverb |

The sound effects are mono. DirectSound spreads each over 2, 6, 7, 8 and 9
by where it is; the game uses no voice below 64, so none of the chip's
own 3D filters.

## Saved games

All four places of the save page are in one file on the hard disk,
`save.dat` in a folder of `U:` (`UDATA\41560018\`) that XAPI names after
the saved game's title.

| Offset | Content |
|---|---|
| 0x00000 | u32 CRC-32 over the first 0x60400 bytes, with this word as 0 |
| 0x00004 | u32 CRC-32 of the program's version text; another one counts as damaged |
| 0x00400 | four places of 0x18000 bytes |
| 0x60400 | 20 bytes of signature by the XDK (`XCalculateSignature`): HMAC-SHA1 over everything before it, with a key of the console's kernel. Then the file ends |

| | Germany | Europe, USA |
|---|---|---|
| Version text | `1.0.12.16-1` | `1.0.12.4-1` |
| Folder | `0C3AAFB99598` | `3E6C4D5C8AFF` |
| Reads the file | 0x00103F20 | 0x00106720 |
| Writes the file | 0x00104860 | 0x00107060 |

Only the version text keeps a German save from the other two versions. With
that word, the checksum and the signature made again, a place loads on all
three.

The percent comes from a function of the object that counts what is done. It
returns 0 to 1 as a float, times 100 and cut off. It can be one more right after
loading than in the saved game, and saving again writes that.

| | Germany | Europe, USA |
|---|---|---|
| Function, `this` is the object | 0x000C0500 | 0x000C04A0 |
| Pointer to the object | 0x0045D6A4 | 0x0046099C |

### A place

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

### The PlayStation 2 version's saves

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

## The Windows version

The PC version (Aspyr, 2004) brings no better pictures or sounds. Its archives
are dated 2003-12-18, a day after the German disc's program, and compared with
the US and German disc:

| | PC |
|---|---|
| Textures | 1697 of 1700 the same to the byte; different are the two fonts and `water 01`. Only on the PC: `croc3_body_lod`, `croc3_tail_lod`, `kg_relief_04` |
| Textures in the datasets | 5794 of 5823 the same |
| Voices and effects | `Data\Geb`, 2059 WAV files: the Xbox ADPCM of `samples.arc`, decoded, to the sample |
| Music | Bink audio in `Data\Dee`, cut off above 15 kHz |
| Films | Bink in `Data\Smo`, 640x480; `movies.arc` is empty |
| `datasets.arc` | 509 MB instead of 291: not compressed |

## Paths the program names

| Path | Use |
|---|---|
| `d:\audiostr.xwb`, `d:\dsstdfx.bin`, `index.ind` | data on the disc |
| `d:\tweak.txt` | not on the disc, likely a developers' file |
| `t:\$u\`, `T:\$C\`, `U:`, `SaveMeta.xbx`, `SaveImage.xbx`, `\save.dat` | saved games |
| `y:\xboxdash.xbe`, `y:\XODash\xonlinedash.xbe`, `d:\dashupdate.xbe` | the console's dashboard |
