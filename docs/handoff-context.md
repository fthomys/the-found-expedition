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
- What is open there is in [handoff.md](handoff.md#next-on-a-mac-the-graphics-card).
- The renderer is Metal, sound goes through Core Audio. Films, title screen and menu were
  seen on all three versions. A real controller, playing by hand, saving and the notebook
  pages were never tried.
- macOS reports trapped accesses as `SIGBUS`. In `lldb` first:
  `process handle SIGBUS SIGSEGV --stop false --notify false --pass true`.
- The game starting by itself after a new preparation has only run on Windows.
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
| `122e5ae`, `b891b6c`, `39eeafe` | when each frame comes (`FE_FRAME_TIMES`), the stutters, the frame rate in the log |
| `04afaf3`, `c931a28` | Harry turns round at once, the three pages of settings |
| `7f5ebb4` | `tools/levels.py` waits until there is a Harry: jumping to a level while the game changed it by itself crashed one visit in a hundred, with older builds as well |

## Decided by the owner

- As much of the translator in C as makes sense, ready-made in the package. Players install
  nothing.
- The launcher looks for updates itself, with the channels stable, nightly and off.
- After an update the disc is prepared again and the game then starts by itself.
- Harry turning round faster is a fix with a switch, off until a player wants it.
- The settings have three pages, the same in the launcher and in the notebook: Picture,
  Improvements for the fixes, and General.
- The display is a window, borderless or full screen. Borderless is what full screen was
  before, so a setting of 1 stays as it looked.
- A release gets its section in `CHANGELOG.md` first, then the push, then the tag.
- Texts for players are plain: no reassuring extra sentences, no stock phrases.
- Macs with Intel processors come later.
- No step that compiles shaders while a disc is prepared: the very first start stands still
  for 70 ms with Vulkan, and from the second start on `shaders.bin` makes all of them ahead
  ([handoff.md](handoff.md#the-first-run)).
- "Found Expedition" is in the game's options, between HUD and Controls, and nowhere else.
- The log keeps Info unless the player chooses otherwise, with all of the start up to the
  first picture.

## The fix for turning round

What slows Harry down is in [game-notes.md](game-notes.md#harry), the fix in
[architecture.md](architecture.md#fixes). It keeps his speed and turns it into the new
direction. Nobody has played with it yet: whether that feels right, above all at the edge of
a cliff, is for the owner to say. `tools/turning.py` only measures how long he needs.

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
