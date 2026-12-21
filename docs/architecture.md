# Architecture

The Found Expedition turns the x86 code of the Xbox game into C on the
player's machine and compiles it into a library, which a native program loads.

```
orig/*.iso -> tools/recompile.py -> gen/<version>/src/*.c -> recomp compile -> gen/<version>/game.dll
                (recomp/)                                     (clang)            |
runtime/, toolkit's src/, SDL3 ------> CMake --------------> the-found-expedition <+
```

## Repository

| Folder | What |
|---|---|
| `config/` | one file per disc: sha256 of its `default.xbe`, entry point, and addresses the analysis needs to be told (`*.seeds.json`) |
| `recomp/` | our own translator in C, which takes over from the toolkit's stage by stage ([below](#translating)) |
| `runtime/` | the program around the game: start, options, window, crash report, overrides |
| `runtime/gpu/` | the renderer |
| `runtime/library/` | what a game library has instead of a C library |
| `patches/` | fixes to the toolkit, applied to a copy of it in `build/toolkit` (`tools/toolkit.py`) |
| `tools/` | translating, building, running, checking |
| `xboxrecomp/` | the toolkit, an unmodified submodule: translator, Xbox kernel, GPU, sound, USB |
| `assets/` | the icons (`tools/icons.py`) |
| `third_party/` | fonts and the font renderer of the launcher |
| `docs/` | this documentation |
| `orig/`, `gen/`, `build/` | the discs, the translated code, the programs; ignored by git |

## Translating

`recomp prepare` unpacks a disc image into `orig/<version>/`, recognises the version
by its hash, runs these stages and compiles the library. `tools/recompile.py` has it
do the stages for all versions side by side:

| Stage | Made by | Result in `gen/<version>/analysis/` |
|---|---|---|
| parse | `recomp/` | sections, libraries and kernel imports of the XBE |
| disasm | `recomp/` | functions, jump targets and references, from every code section |
| recomp | `recomp/` | the C code |
| arrange | `recomp/` | sorted into `gen/<version>/src/`: one file for every 16 KiB of the program, with declarations of its own, so that a small change compiles only the files it touches. Our hooks go in here |

`recomp/` is a program of its own with Capstone and SDL3 built in, SDL3 for files,
processes and threads on every system. Where it does what a stage of the toolkit did,
it reads and writes the same files and has to write the same to the last byte, which
`tools/compare_stages.py` checks; only there does the toolkit's Python still run. It is
fast because it decodes every instruction once and keeps it by its address.

| Command | Files | What they do |
|---|---|---|
| `recomp prepare` | `prepare.c` | all of it for one disc image, or `--again` for a disc in `orig/`, with the lines below |
| `recomp disc` | `disc.c`, `system.c` | recognises the version in a disc image by the sha256 of its `default.xbe` and unpacks the image, as the toolkit's `xiso` does |
| `recomp parse` | `xbe.c`, `kernel_names.c` | the header of the XBE, as the toolkit's `xbe_parser` writes it. The names of the kernel's exports are the toolkit's, written to C by `tools/kernel_names.py` |
| `recomp disasm` | `decode.c`, `functions.c`, `disasm.c` | the instructions, the passes of the toolkit's `functions.py` in the same order, the files |
| `recomp lift` | `code.c`, `lift.c`, `translate.c` | the operands, each instruction as lines of C, then whole functions: blocks, flags from block to block and from caller to callee, the files |
| `recomp arrange` | `arrange.c` | the C code in files of 16 KiB of the program each, with our hooks |
| `recomp compile` | `compile.c` | the game library with clang and lld: only the files whose code, headers, flags or compiler changed (`gen/<version>/objects/state.json`), as many at once as three quarters of the cores |

`recomp lift` knows what the three discs need and ends with an error at anything else.
The toolkit also searches the code for further functions, which takes it a minute and
finds none on our discs; that search is left out. So are its stages `func_id` and
`abi_analysis`: what they find only goes into comments, and which functions have a frame
is known from the disassembly. The comparison leaves those comments out.

`recomp prepare` prints a line whenever something changes, which the launcher reads.
With `--watch` it ends, and everything it started, once its standard input closes.

| Line | Means |
|---|---|
| `@disc usa` | which disc it is |
| `@step disasm` | read, unpack, parse, disasm, recomp, arrange or compile |
| `@progress 0.412 95` | how much of everything is done, and the seconds left |
| `@done usa` | the library is ready |
| `@error unknown-disc ...` | no-file, not-a-disc, unknown-disc, no-space or failed, and the details |

A stage runs again only when its inputs changed: the seeds, the sources of `recomp/`,
whose sha256 is built into the program (`cmake/RecompKey.cmake`), or the list of hooks
for the last stage (`gen/<version>/stamp.json`).

Every guest function becomes one C function named after its address, such
as `sub_0016173B`. The x86 registers are thread-local variables, guest
memory is one block reached through an offset, and an indirect call looks
its target up in a table of all functions.

## One program, a library per disc

The program holds nothing of the game. It recognises the disc by the sha256 of
`default.xbe` (`runtime/disc.c`) and loads the library with its translated code.
The generated names are addresses, so every version has a library of its own.

| In between (`runtime/game_library.h`) | How |
|---|---|
| what the translated code needs: kernel imports, reports, mathematics, copying memory | a table of functions the program hands over. The library uses no C library, so a player needs a compiler and nothing else |
| the guest's registers | one thread-local block in the program (patch 0011). Windows does not let a library name it, so `runtime/library/library.h` finds it through the thread's own table; elsewhere the library takes it from the program by name. On a Mac without Xcode that needs a stand-in for the program at linking, `runtime/library/program.c` |
| our hooks | a variable for each, which the program sets when it loads the library. A hook runs before a function or in its place |

An update of the program works with the library that is there. A player's disc is
prepared again only in these cases, and then only the files that changed are compiled:

| Change | What makes the library too old |
|---|---|
| the table of functions, or the registers | `GAME_LIBRARY_INTERFACE`, raised by hand, and the size of the registers |
| a new hook, or one that now replaces its function | the program misses it in the library |
| a fix in `recomp/`, a seed, a patch to the toolkit | nothing by itself: raise `GAME_LIBRARY_INTERFACE` when players need it |

Everything else in `runtime/` is in the program and needs nothing, and neither does a
hook that is gone.

## Runtime

| File | Does |
|---|---|
| `main.c` | finds the disc and its library, maps guest memory, starts kernel and sound, calls the game's entry point |
| `disc.c` | what differs from disc to disc, and which one it is |
| `library_host.c` | loads the game library, hands it our functions and sets the hooks |
| `version.c` | the project's name and the build line (system, disc, graphics, revision, time of the build), from `cmake/WriteVersion.cmake` at every build |
| `icon.c` | the icons of the launcher's and the game's window |
| `launcher/` | the window that comes first ([launcher.md](launcher.md)) |
| `options.c` | command line, the save folder, the toolkit's switches |
| `settings.c` | what the player can change, kept in `settings.ini`; read and changed on any thread |
| `activity.c`, `discord.c` | the level and the percent on the player's Discord profile: the first asks the game every two seconds, the second passes it to the Discord app on a thread of its own |
| `log.c` | the launcher's log and the level of each line ([launcher.md](launcher.md#the-log)) |
| `saves.c` | the saved games as files ([below](#saved-games)), and reading those of an Xbox and a PlayStation 2 |
| `crash.c` | passes trapped sound and USB registers on; names the guest function and call chain of a crash |
| `console.c` | the console's TV standard, and its sound setting, which follows the sound mode |
| `guest_threads.c` | ids of the game's threads |
| `imports.c` | the kernel functions we answer instead of the toolkit |
| `files.c` | lets other programs read a file the game opened for itself alone |
| `d3d.c` | tells the GPU where to report its progress |
| `window.c` | the window and its keyboard (F3 the frame rate, F9 the next texture pack, F10 the picture of 2004, F11 the full screen); shows the renderer's pictures, with VSync or, when `vsync` is off, without waiting where the system can |
| `startup.c` | the quick start, past the legal notice, the logos and the film before the title |
| `game_text.c` | lines written by the game's own font code, in the light colour of its title screen, for the two below |
| `credit.c` | the project's name and the build line under the title and the main menu |
| `frame_rate.c` | lines at the top left while `show-frame-rate` is on: the frames a second with the mean and the longest frame time, the picture (interface, size, smooth edges, sharp textures, the game's and the screen's rate), and the renderer's draws, time, waiting, memory on the card and new shaders, pipelines and textures of the last second; only in frames that go to the screen ([game-notes.md](game-notes.md#drawing-a-frame)) |
| `menu.c` | "Found Expedition" first on the game's options page, whose two choices move down to make room: the pages Picture (with Display, Graphics and Effects below it), Sound, Controls, Gameplay, Cheats and System in the notebook, which change our settings, in parts of five rows and a row "More" where a page has more than six; "Exit Game"; the menus' ink, solid unless the picture is "Original" |
| `fixes.c` | fixes to how the game plays ([below](#fixes)) |
| `tweaks.c` | notes each of the developers' values when the game registers it, and scales running, jumping, falling damage and the camera's distance as the settings say ([game-notes.md](game-notes.md#tuning-values)) |
| `detail.c` | detail in the distance: makes a camera's level-of-detail scale smaller, after the game worked it out ([game-notes.md](game-notes.md#camera-and-shape-of-the-screen)) |
| `packs.c` | which texture packs there are and which is chosen, for F9, the notebook and the launcher |
| `notice.c` | a line at the top of the screen for two seconds in the game's font, such as the pack F9 chose |
| `frame_pace.c` | at the rate `frame-rate` names, 60 to 1000: the blank at that rate through patch 0017, and each frame measured to the nanosecond in place of the game's whole milliseconds, with the shortest frame time set to it ([game-notes.md](game-notes.md#frame-time)) |
| `cheats.c` | the game's cheats as settings on the page "Cheats": a setting at 0 leaves its byte to the game, so the codes on the title screen still work; any other sets its byte every frame, as the game clears them all ([game-notes.md](game-notes.md#cheats)) |
| `widescreen.c` | answers the game's question for the shape of the screen, and keeps its cameras up to date when the window changes |
| `gamepads.c` | controllers through SDL3, in place of the toolkit's XInput and SDL2; off without a window, so that tests do not follow someone else's controller. Tells `button_pictures.c` what the lowest face button of the one on port 1 is labelled |
| `button_pictures.c` | the buttons in the hints for the controller in use, through `texture_packs.c`: the PlayStation 2's pictures from the disc for a PlayStation controller, A and B, X and Y changed round for a Nintendo one, and LB, RB, LT and RT for black, white, L and R on the rest. The keyboard keeps the game's own |
| `button_art.c` | makes LB, RB, LT and RT at the start from the disc's L1, R1, L and R: their letters go, two of ours come in the game's style ([game-notes.md](game-notes.md#button-pictures)) |
| `sound_device.c` | the sound device through SDL3 on every system, in place of the toolkit's SDL2 and XAudio2 (patches 0006, 0016) |
| `sound_spatial.c` | Windows' spatial sound for headphones: surround as six objects around the listener, as Windows opens such headphones with two channels; nothing on other systems |
| `sound_reverb.c` | a reverb for the positioned effects (mix bins 2, 8 and 9, where the music never plays), in the shape of the level: open, jungle, stone, cave or valley, by the hash of the level's name; eight comb filters and four allpasses a side |
| `sound_mix.c` | the sound chip's last stage: DirectSound's mix bins become stereo, surround 5.1, Pro Logic II or mono, as `sound_device.c` chooses from the sound mode and the device ([game-notes.md](game-notes.md#sound)); handed over by the toolkit (patch 0015); plain C without the system |
| `screenshots.c`, `threads.c` | pictures and call stacks for testing |
| `script.c` | calls functions of the game's scripts at given times (`FE_CALLS`), for testing |
| `manual.c` | reports calls to unknown addresses and untranslated instructions |
| `manual_<version>.c` | the hooks of a disc with their addresses |

The game brings Microsoft's Direct3D, DirectSound, XMV and XAPI inside its
XBE. They are translated like the rest and talk to the hardware, so the
toolkit answers at register level:

| Hardware | Answered by |
|---|---|
| GPU (NV2A) | the pushbuffer executor, which reads the game's commands (`RECOMP_PB_EXEC`), and our renderer behind it; the 2D blitter, which shows the films, is our patch |
| sound chip (APU) | xemu's voice processor (`RECOMP_AC97_READY`); the DSP stage after the mix bins is ours (`sound_mix.c`) |
| controllers | an emulated USB host with one Xbox controller, fed by a gamepad or the keyboard (`RECOMP_USB`) |
| screen timing | vertical blanks at 50 or 60 Hz, as the disc wants; the rate (`RECOMP_VBLANK_HZ`) is our patch, and patch 0017 lets the program change it while the game runs. The game times its frames on `KeTickCount`, which patch 0018 counts every millisecond, as the console does. The GPU waits behind every frame for the next blank (`RECOMP_FLIP_PACING`), also when the game has sent two at once (patches 0012 and 0013) |

`options.c` sets these switches unless the environment already has them.
All of them are described in
[the toolkit's list](../xboxrecomp/docs/runtime/environment-variables.md).

The program's main thread belongs to the window, as macOS demands. The
game starts on a thread of its own with a stack of 64 MB, and every further
guest thread is a thread of the system.

## Fixes

A fix changes how the game plays. It is a hook in `runtime/fixes.c`, the same for every
disc, and does nothing while its setting is 0, so that the game's own code runs alone. The
addresses are in `manual_<version>.c`, what is known about the place is in
[game-notes.md](game-notes.md).

| Fix | Setting | Germany | Europe, USA |
|---|---|---|---|
| Harry turns round at once while he walks or stands: from 60 degrees on, his direction and his velocity follow the stick without the delay of the original | `quick-turn` | 0x0009AA10, 0x0009C900 | 0x0009A9B0, 0x0009C8A0 |

A new one also needs a row in `settings.c`, in `controls_options()` of the launcher with its
texts, and in `choices[]` of `menu.c` on the page Controls or Gameplay. Its hook makes players
prepare their disc again once.

## Saved games

The user folder holds a file for each of the game's four places, shared by all
discs:

| In the user folder | What |
|---|---|
| `Saved games/1 - Crash Site - 12 % - 0h42 - 2026-12-20.sav` | a place. The number at the start says which one, the rest of the name is for people |
| `Saved games/Backups/` | what was replaced, with the time in front, the newest 100 |
| `Console/` | what the game expects on the console's hard disk, its `save.dat` among it |

The game still reads and writes its own `save.dat`
([game-notes.md](game-notes.md#saved-games)). It is made from the files before
the game starts, with the version text of the disc that is played. After the
game wrote it, every place that changed goes into its file. The new file is
complete before the old one is copied to the backups and replaced.

Earlier builds kept the console's layout loose in the user folder. The first
start takes the saved games over from there and leaves those files as they are.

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

## Renderer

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
| `texture_packs.c` | the textures by name: writes them out, draws a pack's picture or another texture of the disc in their place ([below](#texture-packs)) |
| `surfaces.c` | what the game draws into; lives on the card and can be larger than the game's picture |
| `pipelines.c` | blending, depth, stencil and culling as pipelines |
| `known_shaders.c` | keeps every shader and pipeline, and makes them [ahead of the game](#shaders-ahead-of-the-game) |
| `wide.c` | on a wide screen: gives texts and the display, made for 4:3, their shape back and puts the display to the edges, each piece by where the toolkit's interpreter puts its vertices; `surfaces.c` does it for films |
| `timing.c` | what a slow frame spent its time on, for `FE_SLOW_FRAMES`, and when each frame came, for `FE_FRAME_TIMES` |
| `commands.c` | records uploads and draws and sends both to the card |

### Shaders ahead of the game

A new shader takes up to 50 ms on a computer that has never seen it, and the first frame of
a level needs more than a dozen. `shaders.bin` in the user folder therefore remembers every
shader and pipeline the game has needed. From the second start on they are made on threads
of low priority while the title comes up. What the game needs before its turn the renderer
makes itself, as it does with what is new.

The file holds the states of the graphics chip, not finished shaders, so it stays good when
the driver changes. One from another layout of those states is started again. It comes from
the player's disc and is never published.

The very first start cannot know what is coming: the vertex programs are in no file of the
disc ([game-notes.md](game-notes.md#direct3d)).

With `--anti-aliasing` a surface has two textures: one with several samples a
pixel, which is drawn into, and the finished picture. `surfaces.c` brings the
picture up to date when something reads it. Leaves and grass are rectangles
with holes in their texture, so pixel shaders with an alpha test run once per
sample.

The game's memory never sees what was drawn. A copy with the 2D blitter out
of a surface is the exception: it goes back if the target is ordinary
memory. Anything the renderer cannot do is said once in the log as
`[GPU] ... is not supported`.

`--software` uses the toolkit's renderer on the CPU instead, which is slow
and good for comparing pictures.

### Effects on the picture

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

### Texture packs

The game copies a texture's pixels from `textures.arc` to memory as they are
([game-notes.md](game-notes.md#textures)). At the start a thread of its own reads the
names from the disc with a hash of each first level; the renderer hashes the first
level it is given once per upload, and so knows the name of everything it draws.

| In the user folder | What |
|---|---|
| `Texture packs/<pack>/<name>.png` | drawn in place of the texture `<name>`, at any size up to 4096, with its mipmaps made on the card. Loose files in `Texture packs/` come first, then the packs by name, and folders in a pack are searched to four levels. The first picture of a name counts |
| `Textures of the game/<name>.png` | what the game draws, once a name, while `write-textures` is on, or every texture of the disc from "Save all textures" in the launcher's Tools; files there stay: the place to start a pack from |

The pictures are read and decoded on that thread; until one is ready, the game's own
texture is drawn. One the game has not drawn for 1200 frames goes off the card.
`texture-packs` 0, and the picture of 2004, draw the game's own textures; 1 draws all
packs, and any other value one of them: `texture_pack_key()` of its folder's name, so that
it stays the same pack when others come or go. Another choice lets go of the pictures on
the card and reads the files again. The same works for a texture of the disc shown in
place of another.
