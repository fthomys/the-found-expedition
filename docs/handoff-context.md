# Handoff: the context

What one needs to know to go on with the work on another machine, beside
[handoff.md](handoff.md), which says what works, what was not tested and what comes
next. As of 2026-12-20. Delete both pages when they are out of date.

## Starting on another machine

```
git clone --recurse-submodules https://github.com/fthomys/the-found-expedition.git
cd the-found-expedition
make deps
# put the disc images into orig/
make
python3 tools/check.py
```

With a checkout that is there already: `git pull --recurse-submodules`, then `make`. For
Claude Code copy `.claude/memory/*` into its memory folder for this checkout, as
[CLAUDE.md](../CLAUDE.md) says.

Not in git, and so not on the other machine:

| What | How to get it |
|---|---|
| `orig/`, the discs | the images themselves have to be copied |
| `gen/`, the translated code and the libraries | `make` |
| `build/compare/`, what the toolkit wrote | `tools/compare_stages.py` makes it again, some minutes once |
| saved games | on the machine they were played on; tests never need them |

## On a Mac

- The tools need the Python in `.venv`, such as `.venv/bin/python tools/slow_frames.py usa`.
- Speed comes first there, see [handoff.md](handoff.md#next-on-a-mac-the-speed). At 30 frames
  a second the numbers of the stutters cannot be compared with the ones from the Windows PC.
- The renderer is Metal, sound goes through Core Audio. Films, title screen and menu were
  seen on all three versions. A real controller, playing by hand, saving and the notebook
  pages were never tried.
- macOS reports trapped accesses as `SIGBUS`. In `lldb` first:
  `process handle SIGBUS SIGSEGV --stop false --notify false --pass true`.
- `tools/slow_frames.py` and the game starting by itself after a new preparation have only
  run on Windows.
- `tools/update_test.py --packages dist` needs a package, and `tools/package.py` needs
  `dmgbuild` in `.venv`. The test opens a window for a moment, and macOS may ask about the
  local network.
- Not possible there: `tools/installer_test.py` and Direct3D 12. A change to the Windows
  installer or to the Windows part of the updater is only checked by the CI.

## What changed on 2026-12-20

| Commit | What |
|---|---|
| `9b49411`, `536ffa1` | `recomp lift` writes the C code; the toolkit's stages `func_id` and `abi_analysis` are gone |
| `314b928` | updates through the launcher, with channels |
| `633d9a8` | the last page of the Windows installer |
| `04e81af` | plainer texts in launcher and installer |
| `2086ef7` | the sources of `recomp/` count as an input of the translation |
| `be2755f` | the game starts after its disc was prepared again |
| `113992c` | `FE_SLOW_FRAMES` and `tools/slow_frames.py` |
| `ae6d80f` | the README, shorter, with the details in `docs/` |

## Decided by the owner

- As much of the translator in C as makes sense, ready-made in the package. Players install
  nothing.
- The launcher looks for updates itself, with the channels stable, nightly and off.
- After an update the disc is prepared again and the game then starts by itself.
- Harry turning round faster comes as a fix with a switch. The delay is the original's.
- Shaders made ahead of time are wanted, if they help.
- Texts for players are plain: no reassuring extra sentences, no stock phrases.
- Macs with Intel processors come later.

## The stutters, in more detail

Reported by a player with a 12-core processor and an RTX 4080 SUPER, and seen by the owner.
The measurement ran on Windows with an RTX 4080, Vulkan and the US disc.

- Frames of 32 to 34 ms, with 200 to 400 batches and about 1 ms in the renderer. The wait
  for the card was 0.0 to 0.2 ms.
- The toolkit counted 601 flips in 10 seconds, so none was lost. It held 601 flips for
  8.6 seconds together, which is the normal wait for the next blank.
- They come in the menu too, where a frame has 55 batches.
- Most of them were in the first half minute of the run.

A guess, not proven: a frame is ready so close to the vertical blank that it sometimes
slips to the next one. To find out, log when the game asks for the flip, when the blank
comes and when `present()` in `runtime/gpu/renderer.c` runs, and look at the slow ones.
The time the window shows a frame (`gpu_take_frame`, `runtime/window.c`) is not in the
measurement at all.

Here a new shader takes about 3 ms and a new pipeline 0.1 ms, because the driver knows them
from earlier runs. On a computer that runs the game for the first time that can be much
more. That needs a measurement with the driver's cache emptied.

## The fix for turning round

Nothing is written yet. What is known:

- `runtime/gamepads.c` reads the stick at the moment the game asks, without smoothing. The
  delay is therefore in the game's own code for Harry's movement, which has not been looked
  for. Find it in the binary and write it into [game-notes.md](game-notes.md) first.
- Every disc has its own addresses. Those of Europe and the USA are often the same, the
  German ones differ. `tools/find_same.py` helps to find a function on another disc.
- A switch needs an entry in `runtime/settings.c`, a row in `runtime/launcher/launcher.c`
  with its texts in `texts.h`, and one in the notebook (`runtime/menu.c`).
- A new hook makes players prepare their disc again once. Only the changed file is compiled.

## Found out the hard way

- The three discs are the only input there is. Running a stage of the Python toolkit with
  its lines counted (`sys.monitoring`) shows exactly which of it has to be ported.
- The toolkit's `recomp_types.h` is left out when the code is sorted, so `recomp lift` does
  not write it.
- The empty part of a check list in the Windows installer paints the wrong piece of the
  background, but only on a real screen. `tools/installer_test.py` therefore compares the
  list's height with its entries.
- What `open` starts on a Mac gets no environment. The updater passes the folders as
  arguments there.
- A test that sends a program through an installer loses its arguments on the way. It also
  has to set `LOCALAPPDATA` and `XDG_DATA_HOME`.
- A push cancels the build that is running.

## Commands

| Command | Takes on a PC with 16 threads |
|---|---|
| `python tools/build.py --program -j 10` | seconds; up to a minute after a commit, when CMake starts over |
| `python tools/recompile.py` | half a minute for all three discs |
| `python tools/library.py usa` | about 40 seconds |
| `python tools/compare_stages.py` | seconds, or about five minutes after a new seed or patch |
| `python tools/slow_frames.py usa --window --limit 18 --seconds 60` | 80 seconds, with nothing else running |
| `python tools/levels.py usa a05 --jobs 1 --play 8` | one level, to see that the game still runs |
| `python tools/check.py` | before every commit |
