# The program

## What it is made of

| Part | Evidence |
|---|---|
| EOR Engine v2.2, Edge of Reality's own | string `EOR Engine v2.2 built 07:27:43 Dec 16 2003`, sources under `c:\eor\src2` |
| Havok 1.8 physics | `E:\test\hk18\code\hk18\havok\source\hkdynamics\world\world.cpp` |
| qhull, convex hulls for Havok | its error messages |
| an Atari 2600 emulator, which runs Pitfall! and Pitfall II | `.\emulator\Console.cpp`, `Control.cpp`, `M6532.cpp`, `TIA.cpp`; the [menu commands](menus.md#questions-and-commands) `main.emu_1` and `main.emu_2` |
| Direct3D 8, XGraphics, DirectSound, XMV, XAPI of XDK 5659 | library table of the XBE, each in a section of its own except XAPI |
| the shader assembler of XGraphics | its messages in `XGRPH` |

There is no C++ class information: `tools.rtti` finds four type
descriptors and no vtable that points to one.

## Sections

Sizes are the German version's, and nearly the French one's; Europe and USA have 11 KiB more in `.text` and up to 2 KiB
more in `.rdata` and `.data`.

| Section | Germany | Europe, USA | Size | What |
|---|---|---|---|---|
| `.text` | 0x00011000 | 0x00011000 | 0x352F40 | game, engine, Havok, qhull, C runtime |
| `D3D` | 0x00363F40 | 0x00366AE0 | 0x23434 | Direct3D |
| `XGRPH` | 0x00387380 | 0x00389F20 | 0x24220 | XGraphics |
| `DSOUND` | 0x003AB5A0 | 0x003AE140 | 0x2636C | DirectSound; from 0x003BCFF0 (0x003BFB90) on 83 KiB of tables, no code |
| `XMV` | 0x003D1920 | 0x003D44C0 | 0x282CC | video decoder with its Huffman tables |
| `XPP` | 0x003F9C00 | 0x003FC7A0 | 0x7F1C | controllers and memory cards over USB |
| `.rdata` | 0x00401B20 | 0x004046C0 | 0x4A390 | constants, vtables, kernel import table at its start |
| `.data` | 0x0044BEC0 | 0x0044F100 | 0x3CAE0 | variables |
| `DOLBY` | 0x004889A0 | 0x0048BE60 | 0x7180 | program for the sound chip's DSP, not x86 |

## Start-up

| Step | Function | What happens |
|---|---|---|
| 1 | 0x0016173B | entry point; starts the main thread at 0x00163E85 (XAPI) with the C runtime's 0x001616C7 |
| 2 | 0x002C9A40 | `main`: makes the engine objects, starts the game thread |
| 3 | 0x002A3E60 | the main thread sleeps for good (`SleepEx(INFINITE)`) |
| 4 | 0x0030CF90 | start routine of every engine thread: calls the object's second virtual method |
| 5 | 0x002C3910 | game thread: `Init`, then `Run` if that worked, then `Shutdown` |
| 6 | 0x00277B90 | engine `Init`: takes 40 MiB of contiguous memory, then graphics, files, sound and the rest; any of them failing ends the game without a message |
| 7 | 0x00277300 | end of each frame in `Run` |

Two functions lead to the main menu, each from one numbered
[state](objects.md#start-up-and-title-screen) to the next. The first is 0x000C6080:

| State | What happens |
|---|---|
| 0x16 to 0x19 | legal notice: its pictures are loaded, 0.3 s, 5.5 s, 0.3 s |
| 0x1A, 0x1B | film `atvi_logo` |
| 0x1C, 0x1D | film `eor_logo` |
| 0x1E to 0x27 | gives the pictures back, loads what every menu needs |
| 0x28 | done, the title screen takes over |

The title screen, 0x0006C200:

| State | What happens |
|---|---|
| 0 | loads |
| 1, 2 | film `attract`, and its end when a button is pressed |
| 3, 4 | the title; after a while without a button state 5 leads back to the film |
| 6, 7 | the main menu |

## Threads

| Start | The game's name for it | Priority | Job |
|---|---|---|---|
| 0x002C3910 | | 0 | the game |
| 0x002E4770 | `Renderer` | 2 | sends the frame to Direct3D |
| 0x002B1570 | `Resource Loader` | 1 | takes requests from a queue |
| 0x002C2910 | `Resource Prefetcher` | 1 | waits on a queue of its own |
| 0x002C99E0 | `Scheduler` | 15, the highest | waits on a queue of its own; looks after the [streams](sound.md#the-games-streams) |
| 0x00347E2D | | | the XDK's multimedia timers (`timeSetEvent`) |

An engine function that needs the loader asks 0x0030D0F0 whether it runs on
it already. That compares the id the kernel returned when the thread was
made with the one in the thread object (`fs:[0x28]`, +0x12C).

The main loop may be two frames ahead of the GPU. A semaphore of the application object
starts with two credits; a callback the GPU triggers at the end of a frame (0x002E42D0)
returns one.
