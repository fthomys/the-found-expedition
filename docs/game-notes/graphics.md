# Graphics

## Direct3D

The [device](objects.md#direct3d-device) is a static object, 0x00384B90.

A software method is a `NO_OPERATION` with a value in the pushbuffer; the
GPU stops and interrupts. The low five bits choose the job:

| Value | Job |
|---|---|
| 1 | show the next picture |
| 5 | wake a thread that waits for a fence |
| 6, 7 | callback: function in register 0x401A88, context in 0x40186C |
| 9 | write register: offset in 0x401A88, value in 0x40186C |

## A frame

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
- In the fight at the start fire, fireballs and the glow of the jaguar are rectangles added
  to the picture (source alpha, one), tested against the depth but not written to it, after
  everything solid. They cover the screen about 25 times over in one frame, and 119 times
  when the jaguar jumps at the camera; 64 of these are its glow, one draw for each rectangle.
- Textures there: DXT1, DXT3, 8-bit palette, L8, and 32 bits for surfaces.
- A vertex stream with stride 0 gives all vertices the same value. Colours
  arrive that way; read as missing, the glow of fire and hands disappears.
- D3D clears a swizzled texture by calling it linear for that moment
  (surface format type 1 instead of 2) with the size bits still set.

### Vertex programs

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

## Drawing a frame

The main loop asks the graphics object for a draw context, lets the screen that
runs draw into it and ends it ([the functions](addresses.md#drawing)).

The context keeps [where it draws](objects.md#graphics-object-and-draw-context). With 1 the
game draws a whole frame into a texture and shows it again in the following frames, twice as
large: at the start of a level and when the pause notebook opens. What is added to such a
frame comes back with it.

## Text on the screen

The menus and the title screen write through one [font function](addresses.md#text). The
title screen keeps the menu font (hash 0x87764092, from the fonts manager) as long as it
exists. Taking that font from the manager in the first second, before the title screen has
taken it, makes another of the game's threads call the addresses 0 and 0xD2 shortly after.

x counts the 640 columns and y the 448 lines from line 16, both from 0 to 1. The game's
light writing on the title screen is (0.76, 0.70, 0.55, 1), drawn over four dark copies
moved to the four sides.

## Camera and shape of the screen

The [functions](addresses.md#camera) work with the vertical angle and the width over the
height of the picture. 1.31 instead of 640/448 makes up for the TV, which shows 640 pixels
narrower than square ones. The game has no wide mode of its own: it asks the console for its
video flags only to see whether 480p is on.

The game swaps characters, plants and platforms for simpler models by their distance times
the camera's level-of-detail scale s = tan(angle / 2) / tan 25 degrees. The two functions
that work it out are the only ones that use the constant 1 / tan 25 degrees, 2.1445. With s
at 0.35 times its value, `a05` draws 1611 batches a frame instead of 1223.

## Films

The game has a film class of its own. Once a frame 0x002EC000 asks the XDK's decoder
(0x003D2702) for the next picture, which goes into a 32-bit surface, and 0x002E5E80 copies
that into the back buffer with `CopyRects`, which uses the GPU's 2D blitter:

| Subchannel | Class | Methods |
|---|---|---|
| 3 | 0x62, two surfaces | 0x300 format, 0x304 pitches (source low, target high), 0x308 source, 0x30C target |
| 2 | 0x9F, image blit | 0x300 source point, 0x304 target point, 0x308 size, which starts the copy |

The decoder's clock is Direct3D's count of vertical blanks (0x00366F30), taken as 50 or 60 a
second. With more of them it hands out pictures early, eight in a row, and then stops for
300 ms until the sound has caught up.

The XDK's own player, which would use the video overlay, is in the program
but never called. The files are described in [archives.md](archives.md#moviesarc).
