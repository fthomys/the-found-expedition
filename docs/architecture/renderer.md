# Renderer

`runtime/gpu/` draws with the GPU interface of SDL3, a thin layer over
Vulkan, Direct3D 12 and Metal, so one renderer serves all three systems.
Vulkan comes first on Windows and Linux: a new vertex shader takes about
3 ms there and 47 ms with Direct3D 12, whose compiler is Microsoft's. On a
Mac it is Metal, with 1 to 4 ms for a new vertex shader on an M4.

The toolkit's executor hands over each batch as the game sent it, with the
registers of the graphics chip (patch 0005). Everything runs on the
executor's thread:

| File | Does |
|---|---|
| `renderer.c` | a batch, a clear, a copy or a finished frame: reads the registers, picks shaders, textures and targets, records the draw |
| `vertex_shader.c` | a vertex program of the chip as GLSL |
| `pixel_shader.c` | the register combiners and texture stages as GLSL |
| `shader_compiler.c` | GLSL to SPIR-V with glslang, while the game runs |
| `shader_cross.c` | SPIR-V to HLSL for Direct3D 12 and to Metal's language, with SPIRV-Cross |
| `vertices.c` | the game's vertex formats and primitives as one stream and a list |
| `textures.c` | swizzled, palette, compressed and 3D textures; uploads them again when a hash says the game changed them |
| `effects.c` | sharpening, bloom and stronger colours on the world, before the display is drawn over it ([below](#effects-on-the-picture)) |
| `video_memory.c` | what the program has on the graphics card, from DXGI on Windows, whichever interface it draws with; elsewhere not known |
| `texture_packs.c` | the textures by name: writes them out, draws a pack's picture or another texture of the disc in their place ([texture-packs.md](texture-packs.md)) |
| `surfaces.c` | what the game draws into; lives on the card and can be larger than the game's picture |
| `pipelines.c` | blending, depth, stencil and culling as pipelines |
| `known_shaders.c` | keeps every shader and pipeline, and makes them [ahead of the game](#shaders-ahead-of-the-game) |
| `wide.c` | on a wide screen: gives texts and the display, made for 4:3, their shape back and puts the display to the edges, each piece by where the toolkit's interpreter puts its vertices; `surfaces.c` does it for films |
| `timing.c` | what a slow frame spent its time on, for `FE_SLOW_FRAMES`, and when each frame came, for `FE_FRAME_TIMES` |
| `commands.c` | records uploads and draws and sends both to the card |

## Surfaces

With `--anti-aliasing` a surface has two textures: one with several samples a
pixel, which is drawn into, and the finished picture. `surfaces.c` brings the
picture up to date when something reads it. Leaves and grass are rectangles
with holes in their texture, so pixel shaders with an alpha test run once per
sample. Light that is only added to the picture is left out: it has no edges worth it, and
[the first fight](../game-notes/graphics.md#a-frame) covers the screen with it a hundred
times in one frame.

The game's memory does not see what was drawn, except through a copy with the 2D blitter out
of a surface, which goes back if the target is ordinary memory. Anything the renderer cannot do is said once in the log as
`[GPU] ... is not supported`.

`--software` uses the toolkit's renderer on the CPU instead, which is slow
and good for comparing pictures.

## Shaders ahead of the game

A new shader takes up to 50 ms on a computer that has never seen it, and the first frame of
a level needs more than a dozen. `shaders.bin` in the user folder therefore remembers every
shader and pipeline the game has needed. From the second start on they are made on threads
of low priority while the title comes up. What the game needs before its turn the renderer
makes itself, as it does with what is new.

The file holds the states of the graphics chip, not finished shaders, so it stays good when
the driver changes. One from another layout of those states is started again. It comes from
the player's disc and is never published.

The very first start cannot know what is coming: the vertex programs are in no file of the
disc ([graphics.md](../game-notes/graphics.md#vertex-programs)).

## Effects on the picture

`renderer.c` remembers the surface the world is drawn into with a depth test. At the
first draw of the display (its camera has the shape of 640x448) or of anything flat
after the world, such as a fade or the copy to the screen, `effects.c` runs once a
frame over that surface:

| Pass | Size | What |
|---|---|---|
| copy | full | the world so far, to read while its picture is written |
| bright parts | a quarter each way | what is brighter than a level's threshold, four taps a pixel |
| blur | a quarter | a Gaussian of nine taps, across, then down |
| finish | full | sharpening that stays between the brightest and darkest of the four neighbours, so edges get no halo; saturation and contrast; the bloom added |

`sharpen`, `bloom` and `colors` each have the levels 0 to 2; at 0 the passes are
skipped. Ambient occlusion and depth of field need the depth buffer, which cannot be
read while it has several samples a pixel.
