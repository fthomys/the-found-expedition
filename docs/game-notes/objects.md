# Objects

Fields of the game's objects in memory, the same in all four versions. Where the objects
are is in [addresses.md](addresses.md). Records that come from a file of the disc are on the
page of that file, such as [menus.md](menus.md).

## Direct3D device

| Offset | Meaning |
|---|---|
| +0x00, +0x04 | write position in the pushbuffer and where it has to wrap |
| +0x2C | number of the last fence sent |
| +0x30 | address of the semaphore the GPU reports finished fences in |

## Engine

| Object | Field | Meaning |
|---|---|---|
| application | +0x05 | not 0: every frame counts as a fixed time instead of the measured one |
| application | +0x0C | semaphore with two credits: how far the main loop may be ahead of the GPU |
| thread | second virtual method | what it does |
| thread | +0x12C | its id from the kernel |
| game thread | virtual methods +0x48, +0x4C, +0x50 | `Init`, `Run`, `Shutdown` |
| loader | +0x48 | queue of its requests |

## Start-up and title screen

| Object | Field | Meaning |
|---|---|---|
| start-up | +0x64, +0x68 | state, and the next one |
| start-up | +0x6C | time spent in the state |
| title screen | +0x0C, +0x10 | state, and the next one |
| title screen | +0xCC | the menu font, from its constructor to its destructor |
| title screen | virtual method +0x0C | draws the title or the main menu into the frame's draw context, its one argument |

## Graphics object and draw context

| Object | Field | Meaning |
|---|---|---|
| graphics object | +0x0C, +0x10 | width and height of the screen |
| graphics object | virtual methods +0x38, +0x3C | begin and end a frame |
| graphics object | virtual method +0x7C | width over height of the screen |
| draw context | +0x18 | where it draws, 0 for the screen |

## Font

| Field | Meaning |
|---|---|
| +0x50 to +0x58 | size |
| +0x5C | colour, four floats with the alpha last |

## Camera

| Field | Meaning |
|---|---|
| virtual method +0x04 | draws with this camera from now on |
| virtual method +0x24 | sets the projection |
| +0x170 | the projection's matrix |
| +0x184 | 1 / tan(angle / 2), from the projection |
| +0x210, +0x214 | s squared and 1 / s of the [level-of-detail scale](graphics.md#camera-and-shape-of-the-screen) |
| +0x220 | pointer to its values: angle +0x38, shape +0x3C, near +0x40, far +0x44 |

The main camera is 0x10 into its object, which also has its position at +0x5CC0, the angle
at +0x5D58 and the shape at +0x5D5C.

## Harry

| Field | Meaning |
|---|---|
| +0x1D0 | where he stands, x, y and z |
| +0x320 | where his body is, x, y and z; z (+0x328) rises when he jumps |
| +0x330, +0x334 | velocity |
| +0x33C, +0x340 | the direction he faces, and the one he shall face, in radians |
| +0x344 | speed |
| +0x3DC | state, 16 bits |
| +0x440, +0x44C | the camera's directions to its side and backwards, x and y |
| +0x65C | 1 while his controls are locked |
| +0x660 | the treasure he takes |
| +0xB80, +0xB84 | the stick, forwards and sideways |

A row in the table of his [states](harry.md#states) has 48 bytes:

| Field | Meaning |
|---|---|
| +0x00 | number |
| +0x04 | name |
| +0x08 | animation |
| +0x10 | function that runs in every frame |

He also has the object that is asked for actions at +0x73C, his things at +0x93C, where he wants to aim up or down at
+0x1308, and for the ice picks the one that struck last at +0x12C0, whether each may strike at +0x12C4 and the time since
the last stroke at +0x12C8. +0xB88 and +0xB8C are the right stick. His things are a list of four, up, right, down and left
on the cross, and the one in his hand at +0x10; virtual method +0x34 of a thing says what it is: 0 sling, 1 torch,
2 pickaxe, 3 TNT, 4 shield, 5 raft, 6 canteen, 8 stink bomb.

He keeps whether he has learned each of his [better moves](harry.md#moves-he-learns) as two numbers, first 1 or 0, then
the hash the scripts call it by: rising strike +0x1904, super shot +0x190C, breakdance +0x1914, dash +0x191C, dive +0x1924,
smash +0x192C.

## Controls

| Object | Field | Meaning |
|---|---|---|
| controller | +0x58, +0x5C to +0x68 | buttons as a mask, then the left and the right stick, x and y, -1 to 1 |
| controller | +0x6C, +0x80 | the same again, which the actions are made from |
| controller | +0x9C | XAPI's state of the gamepad |
| what is asked | +0x00 | its data: buttons now and before at +0x00 and +0x04, all buttons since the last frame at +0x08 |
| its data | +0x1AC | first of the actions: number +0x18, state +0x1C (1 held, 2 pressed, 4 let go), next one +0x10 |
| its data | +0x1B8 | 1 once the press is used up |

## Follow camera

| Field | Meaning |
|---|---|
| +0x0B4, +0x0CC | what it looks at, and where it is |
| +0x140, +0x144, +0x148 | the angle, the distance and the height it wants |
| +0x14C, +0x150, +0x154 | the distance, the height and the angle it has, in radians. Height 0 is level with what it looks at, more is above |
| +0x3B0, +0x3D0 | the most and the least height |
| +0x64C | whom it follows |

## Beasts

Harry's enemies, animals and the [explorers](explorers.md).

| Field | Meaning |
|---|---|
| +0x60 | the frame it was drawn in last |
| +0x360 | where it is, x, y and z |
| +0x370 | where it was a frame before |
| +0x3B0 | time in its state |
| +0x3B4 | number of its state |
| +0x3C4 | its state, 0x58 bytes, which begin with a pointer to the record of the data set |

Only an explorer has these:

| Field | Meaning |
|---|---|
| +0x6F0 | not 0: Harry's controls come back at the end of the line |
| +0x708 | the idol he offers |
| +0x70C | 1 when Harry has it |
| +0x74C | speed of his fall, x, y and z |

## Scripts and levels

| Object | Field | Meaning |
|---|---|---|
| context of a script | +0x08 | index of the top cell |
| context of a script | +0x20 | pointers to the cells begin |
| cell | +0x08 | value, behind the virtual methods and a reference count |
| object behind 0x0047D168 | +0x1C | the running level, which has the hash of its name at +0x0C |
| interface object | +0x28 | page to open, 5 for saving |

## Registry of the tuning values

| Field | Meaning |
|---|---|
| +0x08 | number of values |
| +0x0C | list of the values, 12 bytes each: +0 address, +4 name, +8 kind |
| +0x14 | name of the file |

## Menus

| Object | Field | Meaning |
|---|---|---|
| data set | +0x14 | its types |
| choice on a page | +0x110 | its record |
| choice on a page | +0x118 | the entry shown |
| page, question | +0x64 | its items, each entry an item and at +0x08 the next entry |
| page, question | +0xB0 | the item that is chosen; virtual method +0xEC chooses another |
| question in a window of its own | +0x18, +0x5C | the chosen answer, and how many there are |
| question in a window of its own | +0x20, +0x30, +0x40 | the window, the text and the answers, each as width, height, x and y, 0 to 1. So +0x4C is how high the first answer stands, and +0x44 the room all of them take |
| item | +0x74 | flags, 0x10: it can be chosen |
| item | virtual method +0xD0 | its place: x, 0 and y, 0 to 1 |
