# Handoff: on to the Mac

Written on 2026-12-20 on the Windows PC, for whoever goes on with the work on the
Mac. Everything is committed and pushed. Delete this file once the Mac is at the
same point as Windows; what stays true belongs into [docs/](docs/README.md).

## Start on the Mac

Needed first: Xcode's command line tools, Python 3.10 or newer, Homebrew, and the
image of your own disc.

```
git clone --recurse-submodules git@github.com:fthomys/the-found-expedition.git
cd the-found-expedition
make deps                    # CMake, Ninja, and capstone in .venv
cp /path/to/your/disc.iso orig/
make GAME=germany
make run GAME=germany
```

With a clone that is already there: `git pull --ff-only`, then
`git submodule update --init`. Discs are never in git, so the image has to be
copied over by hand.

The first build takes a while: on the 16-thread PC one version needs 4:26 minutes
to unpack and translate and 3:11 to compile. How long a Mac takes is not known.

For Claude Code, copy `.claude/memory/*` into its own memory folder for this
checkout, as [CLAUDE.md](CLAUDE.md) says. The owner's personal notes are not in the
repository; they are only on the Windows PC.

## What is known about the Mac

| | |
|---|---|
| Seen on an M4 | all three versions build with Apple's compiler and show films, title screen and main menu with Metal, in the window and without; sound through Core Audio; the US version loads a05 and b01 at 30 frames a second |
| Fixed | the software-method trap protected 4 KB, macOS pages are 16 KB (patch 0010) |
| Never tried | a real controller, playing by hand, saving and loading, the notebook pages, Intel Macs |

Where trouble is most likely, in the order the game gets there:

1. **Memory and hardware registers.** `runtime/crash.c` passes trapped accesses on
   to the toolkit, which decodes them for arm64. macOS reports them as `SIGBUS`. In
   `lldb`: `process handle SIGBUS SIGSEGV --stop false --notify false --pass true`.
   On Linux the films only worked once all 4 GB of the console's addresses were
   reserved at the start (`RECOMP_EXT_VMA` in `runtime/options.c`). The Mac does not
   do that yet: try `RECOMP_EXT_VMA=1` if memory for them cannot be mapped.
2. **Shaders.** `shader_to_msl` in `runtime/gpu/shader_cross.c` has never met a
   real Metal compiler. `FE_GPU_DEBUG=1` turns on SDL's checks.
3. **The picture.** Anti-aliasing, leaves and grass, the depth buffer. Compare with
   `--original-picture 1`, and with `--anti-aliasing 1`.
4. **Sound and controllers**, both through SDL3: `runtime/sound_device.c`,
   `runtime/gamepads.c`.

A run without a window says the most at once:

```
.venv/bin/python tools/run.py germany --seconds 30
```

The log, a picture a second and the saved games of the test go to
`build/runs/germany/`. `--software` and `--dump-threads` do not exist on macOS.

## Done last, on Windows

- "The Found Expedition" is in the main menu and the pause menu, with the pages
  Picture and Game, and no longer in the options.
- "Exit Game" in the main menu ends the program after a question.
- Quick start: the title screen is there after two seconds. "As in 2004" on the
  page Game, or `--quick-start 0`, brings the legal notice and the films back.
- A new hook costs two minutes for all three versions instead of ten and more.
- The CI builds on Linux, Windows and macOS with every push that touches code.

Tested with hidden runs on all three versions, not yet by the owner. The pause menu
and "Default Values" were tried on the US and German version, the start of 2004 on
the European one.

## Next

1. The game on the Mac: title screen, main menu, first level.
2. The launcher. The owner's decisions and the measured times are in
   [launcher-decisions.md](.claude/memory/launcher-decisions.md), the steps in
   [docs/roadmap.md](docs/roadmap.md#5-launcher-and-packages). It begins with
   splitting the program, so that only the translated code is compiled on the
   player's machine.
3. More pages in the notebook: window and monitor, sound, controls.

Still open with the owner: whether the final name is free to use, the licence
before a release, and what was played on Linux so far.
