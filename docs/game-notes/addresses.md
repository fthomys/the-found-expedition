# Addresses

Functions and variables of the program. Europe and USA have the same layout, so they
share a column. France has Germany's addresses for all code. Its texts are 24 bytes longer at
the end of `.rdata`, so that every variable, from 0x0044BEC0 on, is 0x20 later there. What stands at an address is explained on the page named above each table,
the fields of an object in [objects.md](objects.md). The functions the analysis had to be told
about are in [coverage.md](../coverage.md#functions-the-analysis-cannot-see).

## Start and main loop

[program.md](program.md#start-up)

| Germany | Europe, USA | What |
|---|---|---|
| 0x0016173B | 0x00163E3B | entry point |
| 0x00163E85 | 0x00166585 | XAPI starts the main thread here |
| 0x001616C7 | 0x00163DC7 | start of the C runtime |
| 0x002C9A40 | 0x002CC420 | `main` |
| 0x002A3E60 | 0x002A6560 | the main thread sleeps for good |
| 0x00277B90 | 0x0027A290 | engine `Init` |
| 0x000C6080 | 0x000C6020 | legal notice, logos and loading, from state to state |
| 0x0006C200 | 0x0006C1A0 | the title screen, from state to state |
| 0x000C7420 | 0x000C73C0 | draws a frame of the main loop |
| 0x00277300 | 0x00279A00 | end of each frame |
| 0x0047D170 | 0x00480650 | the application object |

## Threads

[program.md](program.md#threads)

| Germany | Europe, USA | What |
|---|---|---|
| 0x0030CF90 | 0x0030F660 | start routine of every engine thread |
| 0x002C3910 | 0x002C6010 | the game |
| 0x002E4770 | 0x002E6E40 | sends the frame to Direct3D |
| 0x002B1570 | 0x002B3C70 | the loader |
| 0x002C99E0 | 0x002CC3C0 | waits on a queue of its own, uses DirectSound |
| 0x002C2910 | 0x002C5010 | waits on a queue of its own |
| 0x00347E2D | 0x0034A4FD | the XDK's multimedia timers |
| 0x0030D0F0 | 0x0030F7C0 | whether the caller is the loader |
| 0x0030D1F0 | 0x0030F8C0 | makes an engine thread |
| 0x0043EF98 | 0x004421C0 | the six priorities it chooses from |

## Direct3D

[graphics.md](graphics.md#direct3d)

| Germany | Europe, USA | What |
|---|---|---|
| 0x00384B90 | 0x00387730 | the device, a static object |
| 0x00384B88 | 0x00387728 | its address |
| 0x00364600 | 0x003671A0 | `CreateDevice` |
| 0x00370330 | 0x00372ED0 | does the work of `CreateDevice` |
| 0x0036B930 | 0x0036E4D0 | makes the pushbuffer, right after the semaphore |
| 0x0036BF20 | 0x0036EAC0 | waits for a fence |
| 0x0036BC50 | 0x0036E7F0 | `InsertCallback` |
| 0x003660D0 | 0x00368C70 | `CopyRects` |
| 0x0036F450 | 0x00371FF0 | picks the display mode |
| 0x00382C30 | 0x003857D0 | table of the display modes: 185 rows of 12 bytes with flags, width, height, mode |
| 0x003846D8 | 0x00387278 | cached answer of the kernel about cable, TV standard and refresh rate |
| 0x00408F30 | 0x0040BAD0 | the disc's [TV standard](discs.md#tv-standard) |
| 0x00372040 | 0x00374BE0 | graphics interrupt |
| 0x00372560 | 0x00375100 | runs the software methods |
| 0x002E42D0 | 0x002E69A0 | callback of the GPU at the end of a frame |

## Drawing

[graphics.md](graphics.md#drawing-a-frame)

| Germany | Europe, USA | What |
|---|---|---|
| 0x0047DA80 | 0x00480F60 | holds the graphics object |
| 0x0043A488 | 0x0043D6B8 | the graphics object's vtable |
| 0x002C3DE0 | 0x002C64E0 | begins a frame, virtual method +0x38 of the graphics object; its argument says where to draw, 0 for the screen, and it returns the context |
| 0x002C4540 | 0x002C6C40 | ends the frame of a context, virtual method +0x3C; only a context that draws to the screen goes on to be shown |
| 0x002AEB10 | 0x002B1210 | returns width over height of the screen, 1.31 on the American disc and 1.38 on the European ones; virtual method +0x7C |

## Camera

[graphics.md](graphics.md#camera-and-shape-of-the-screen)

| Germany | Europe, USA | What |
|---|---|---|
| 0x00469E80 | 0x0046D180 | address of the object the main camera is in |
| 0x0028A120 | 0x0028C820 | sets a camera's projection: vertical angle in degrees, width over height, near, far; virtual method +0x24 |
| 0x0029BEA0 | 0x0029E5A0 | the same method of the plain camera class, which keeps only the matrix; the notebook calls it every frame with a fixed 1.31 on every disc |
| 0x00289FD0 | 0x0028C6D0 | draws with a camera from now on; virtual method +0x04 |
| 0x0029B0F0 | 0x0029D7F0 | the main camera hands its angle and shape to 0x0028A120 |
| 0x0005D190 | 0x0005D190 | scenes with black bars: the shape moves to 16:9, the bars cover what is left |
| 0x0029BE60 | 0x0029E560 | works out a camera's level-of-detail scale |
| 0x0029C610 | 0x0029ED10 | the same after setting the projection |

## Text

[graphics.md](graphics.md#text-on-the-screen)

| Germany | Europe, USA | What |
|---|---|---|
| 0x002AE2E0 | 0x002B09E0 | draws a string; `this` is the font, then the context, the text, 1 for UTF-16, x, y, horizontal alignment (2: centred), vertical alignment (1: y is the bottom) and 0; takes its 32 bytes off the stack |
| 0x002AD6E0 | 0x002AFDE0 | sets the size (menus use 11 to 17), the screen's height over its width as a float, and 1 |
| 0x002AD8D0 | 0x002AFFD0 | binds the font's page again in a context |
| 0x002AE060 | 0x002B0760 | measures a string: where to put its width and height (0 to 1), the text, 1, 0 |
| 0x0006C8C0 | 0x0006C860 | the title screen's draw function |
| 0x00030960 | 0x00030960 | draws the title screen's light writing over its dark copies |
| 0x0045D0D0 | 0x004603C8 | colour of the title screen's light writing |
| 0x0047DC28 | 0x00481108 | the fonts manager |
| 0x00283C20 | 0x00286320 | hands out a resource of a manager by the hash of its name; `this` is the manager, then the hash, 0 and 0 |

## Films

[graphics.md](graphics.md#films)

| Germany | Europe, USA | What |
|---|---|---|
| 0x002EBB00 | 0x002EE1D0 | the methods of the game's film class begin |
| 0x002EC000 | 0x002EE6D0 | asks for the next picture, once a frame |
| 0x003D2702 | 0x003D52A2 | the XDK's decoder |
| 0x00366F30 | 0x00369AD0 | Direct3D's `GetDisplayFieldStatus`, with the count of vertical blanks; only the decoder calls it |
| 0x002E5E80 | 0x002E8550 | copies the picture into the back buffer |

## Frame time

[frame-time.md](frame-time.md)

| Germany | Europe, USA | What |
|---|---|---|
| 0x00277190 | 0x00279890 | counts the pictures of the screen in a frame from the measured time, its one argument; ecx is the application object |
| 0x00462190 | 0x00465488 | frame time in seconds, the mean of the last three measurements |
| 0x00462194 | 0x0046548C | 1 / frame time + 0.5 |
| 0x0046218C | 0x00465484 | pictures of the screen per frame, 1 to 15 |
| 0x004751E0 | 0x004786C0 | shortest frame time, 1/50 or 1/60 |
| 0x00277A53 | 0x0027A153 | sets the shortest frame time when the device starts |

## Harry

[harry.md](harry.md)

| Germany | Europe, USA | What |
|---|---|---|
| 0x00450A80 | 0x00453D60 | table of his states |
| 0x0009DA20 | 0x0009D9C0 | state `walkrun`, every frame |
| 0x0009AA10 | 0x0009A9B0 | does the work of `walkrun` |
| 0x0009C900 | 0x0009C8A0 | state `idleturn`, every frame |
| 0x00084710 | 0x000846B0 | his direction follows the stick |
| 0x0008F510 | 0x0008F4B0 | takes a treasure his hands reach |
| 0x000A1B90 | 0x000A1B30 | state `grab`, every frame |

## Controls

[controls.md](controls.md)

| Germany | Europe, USA | What |
|---|---|---|
| 0x0047DBB8 | 0x00481098 | address of the list of the four controllers |
| 0x002B0EE0 | 0x002B35E0 | reads all controllers, once a frame |
| 0x002B0BE0 | 0x002B32E0 | reads one: its buttons as a mask and its sticks |
| 0x002AFFE0 | 0x002B26E0 | makes the actions from a mask and four axes, its one argument; `this` is the object that is asked |
| 0x002AFBA0, 0x002AFD90, 0x002AFE80 | 0x002B22A0, 0x002B2490, 0x002B2580 | whether an action is held, was just pressed, was just let go |
| 0x002AFCC0, 0x002AFE30 | 0x002B23C0, 0x002B2530 | the last two again, using the press up |
| 0x002AED40 | 0x002B1440 | an axis: the stick, then 0 for sideways and 1 for upwards |
| 0x00457A10 | 0x0045ACF0 | the table of the actions and their buttons |
| 0x0045D6AC | 0x004609A4 | address of Harry |
| 0x00089E40 | 0x00089DE0 | reads what Harry shall do; only while he can be moved |
| 0x00098EF0 | 0x00098E90 | aiming with the sling, every frame |
| 0x000A13F0 | 0x000A1390 | aiming to throw, every frame |
| 0x00096190 | 0x00096130 | the strokes of the ice picks |
| 0x0015E4D0 | 0x00160BD0 | the joystick and switches of the Atari games: up 1, down 2, left 4, right 8, fire 0x10 and 0x20, reset 0x40 |
| 0x0046D4C4 | 0x004709A4 | address of the emulator of the Atari games; +0x18 is the running game, 0 for none |
| 0x0046B25D | 0x0046E55D | a byte, 1 while an Atari game is paused, as it is at its start |
| 0x0004D840 | 0x0004D840 | the follow camera, every frame; `this` is the camera |
| 0x00043C00 | 0x00043C00 | moves its three values towards the ones it wants |

## Explorers

[explorers.md](explorers.md)

| Germany | Europe, USA | What |
|---|---|---|
| 0x00024BD0 | 0x00024BD0 | a beast's frame |
| 0x00011670 | 0x00011670 | a beast's speed, from where it was a frame before |
| 0x00069700 | 0x000696A0 | whether an explorer goes on in this frame |
| 0x00068B90 | 0x00068B30 | begins his farewell |
| 0x00069A70 | 0x00069A10 | ends it |
| 0x0005BEA0 | 0x0005BEA0 | locks Harry's controls and starts the wide picture |
| 0x0005BF50 | 0x0005BF50 | ends both |

## Tuning values and cheats

[tuning.md](tuning.md)

| Germany | Europe, USA | What |
|---|---|---|
| 0x000971F0 | 0x00097190 | registers all values; each is `push kind; push name; push address; mov ecx, registry; call` |
| 0x002C0290 | 0x002C2990 | registers one: the address, the name and the kind (2 a float, 1 and 4 switches) as arguments |
| 0x0047E458 | 0x00481938 | the registry |
| 0x00469044 | 0x0046C344 | the last ten buttons on the title screen, as letters |
| 0x00469050 | 0x0046C350 | 13 bytes, one for each cheat |
| 0x00469068 | 0x0046C368 | fades while the title screen shows a cheat; the byte before it is set for that long |
| 0x00030900 | 0x00030900 | sets all 13 to 0 |
| 0x000C75B0 | 0x000C7550 | calls the one above; has no direct caller itself |

## Scripts and levels

[scripts.md](scripts.md)

| Germany | Europe, USA | What |
|---|---|---|
| 0x002DE3D0 | 0x002E0AA0 | takes the top cell off a script's stack |
| 0x000E0F10 | 0x000E3750 | `LoadLevel(r)` |
| 0x000E0F50 | 0x000E3790 | `StartLevel(r)` |
| 0x002D9E20 | 0x002DC4F0 | `GetCurLevel()` |
| 0x000E2920 | 0x000E5160 | `StartSaveUi()` |
| 0x0045D6A0 | 0x00460998 | the level manager |
| 0x0014CA90 | 0x0014F190 | the level manager's start of a level |
| 0x0047D168 | 0x00480648 | leads to the running level |
| 0x0046B220 | 0x0046E520 | address of the interface object |

`tools/script_functions.py` prints the addresses of all 953 script functions.

## Menus

[menus.md](menus.md)

| Germany | Europe, USA | What |
|---|---|---|
| 0x0028E050 | 0x00290750 | finds a type in a data set by its name; `this` is the set |
| 0x0028E140 | 0x00290840 | finds a record by type and name; every menu goes through here |
| 0x00126050 | 0x00128820 | makes the items of a page |
| 0x000D7430 | 0x000D9C70 | carries out a command, its first argument |
| 0x00128270 | 0x0012AA40 | makes a choice ready |
| 0x002ACA00, 0x002ACAA0 | 0x002AF100, 0x002AF1A0 | read and write a whole number in the list of values |
| 0x0047D970 | 0x00480E50 | the list of values |
| 0x002AC4A0 | 0x002AEBA0 | reads from it: the list, the caller's object, 0, the name's hash, where to put the value, and the value when there is none |
| 0x002AC560 | 0x002AEC60 | writes to it: the same without the last argument |
| 0x00307A70 | 0x0030A140 | hash of a name, its one argument |
| 0x0047C620 | 0x0047FB00 | the menus' colours, four floats each with the alpha last; the first three are the dark ink |
| 0x0045D0FC | 0x004603F4 | the dark ink's alpha, 0.784 |
| 0x0011E6F0 | 0x00120ED0 | fills the menus' colours |
| 0x00293D20 | 0x00296420 | a page or a question, every frame: goes to the next item when a direction is held |
| 0x00422838 | 0x00425A80 | virtual methods of an item that is only a text |
| 0x00422338, 0x004226E0 | 0x00425580, 0x00425928 | of one with a value to change: a choice, a slider |
| 0x0041D3C0, 0x004225C8 | 0x00420608, 0x00425810 | of a place for a saved game, and of a place on the map |
| 0x0047C5E0 | 0x0047FAC0 | points to the function that plays the sound of going to another item |
| 0x0003FEC0 | 0x0003FEC0 | a question in a window of its own, every frame: answers with the number of the chosen one, -1 while there is none, -2 for back |
| 0x00040790, 0x0003FFE0 | the same | lays such a question out, and draws it |
| 0x0011F3C0 | 0x00121BA0 | a question of the pause menu, every frame: carries out the answer's command and does nothing for back |
| 0x0006AA50 | 0x0006A9F0 | another kind of question, in a level; its chosen answer is at +0x1C |

## Sound

[sound.md](sound.md)

| Germany | Europe, USA | What |
|---|---|---|
| 0x0034C56E | 0x0034EC3E | XAPI's answer for the setting: mono with the RF adapter (3 in `HalBootSMCVideoMode`), no encoded output with the standard cable (6) |
| 0x003D10A0 | 0x003D3C40 | DirectSound keeps the answer here |
| 0x003BAB4D | 0x003BD6ED | refuses with 0x88780032 to switch the encoder on unless the setting has 0x30000 |
| 0x003D0D9C | 0x003D393C | DirectSound's nine default mix bin sets, each a count and a pointer to pairs of bin and volume |
| 0x003B4F4A | 0x003B7AEA | DirectSound's interrupt routine; queues its DPC |
| 0x003B45DB | 0x003B717B | the DPC's walk through all playing voices |
| 0x003AB62C | 0x003AE1CC | DirectSound's lock: raises the IRQL to 2 |
| 0x003B5CF1 | 0x003B8891 | a stream gets a packet |
| 0x003B5B1D | 0x003B86BD | the DPC looks after a stream |
| 0x003B5A39 | 0x003B85D9 | called by both: takes finished lists off and fills empty ones |
| 0x003B534E | 0x003B7EEE | puts a packet's segments into a list |
| 0x003B54B1 | 0x003B8051 | gives a list to the sound chip |
| 0x003B5886 | 0x003B8426 | takes a finished list off |
| 0x004641C0 | 0x004674B8 | the game's own six streams, 0x74 bytes each |
| 0x002F0450 | 0x002F2B20 | the scheduler's walk through them |
| 0x002F03B0 | 0x002F2A80 | looks after one of them |
| 0x002EFB00 | 0x002F21D0 | reads its next packet |
| 0x002EFC70 | 0x002F2340 | hands a packet to DirectSound |
| 0x002F00B0 | 0x002F2780 | starts a stream |
| 0x00310D10 | 0x003133E0 | looks for finished reads and calls their answers |
| 0x002EFF60 | 0x002F2630 | the answer for a stream: sets it up |
| 0x002EF800 | 0x002F1ED0 | stops a stream |
| 0x002EF770 | 0x002F1E40 | gives back what a slot holds |

## Saved games

[saved-games.md](saved-games.md)

| Germany | Europe, USA | What |
|---|---|---|
| 0x00103F20 | 0x00106720 | reads `save.dat` |
| 0x00104860 | 0x00107060 | writes `save.dat` |
| 0x0045D6A4 | 0x0046099C | address of the object that counts what is done |
| 0x000C0500 | 0x000C04A0 | how much is done, 0 to 1 as a float; `this` is that object |
