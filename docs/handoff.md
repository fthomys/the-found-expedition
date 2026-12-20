# Handoff

Where the work stands on 2026-12-20 and how to go on. The whole list is in the
[roadmap](roadmap.md), the rules are in [CONTRIBUTING.md](../CONTRIBUTING.md), and what
one needs to know on another machine is in [handoff-context.md](handoff-context.md).
When this page is out of date, replace it.

## Seen working

| What | How it was seen |
|---|---|
| Every level on the German, European and US disc | `tools/levels.py`, some seconds in each |
| Our translator writes what the Python toolkit writes | `tools/compare_stages.py`, every file on all three discs |
| A whole first start of the Windows package, 51 seconds | the launcher without a window, Python not on the path |
| [Updates](launcher.md#updates) through the launcher | `tools/update_test.py` with a stand-in for GitHub, in the CI on every system |
| A disc is prepared again after an update, then the game starts | with a stand-in for the preparation |
| The game on a Discord profile | `tools/discord_test.py` with a stand-in for the app |

## Not tested

- An update from GitHub itself, up to the installed new version. Only the question
  whether there is one was asked for real.
- The last page of the Windows installer on a screen. The strip with the wrong piece of
  the map should be gone, but the pictures of `tools/installer_test.py` never showed it.
- Discord with the real app.
- A first start with a disc from the packages on Linux and macOS, and playing a level
  on Linux.
- Saved games straight from a real Xbox or PlayStation 2.

## Next on a Mac: the speed

The owner goes on there and wants the game to run faster on it. Last seen on an M4, earlier
on 2026-12-20: the US version plays `a05` and `b01` at 30 frames a second. That is exactly
half of 60, so every frame may just miss the next refresh. Nobody has measured why.

1. Measure again first, as a lot has changed since:
   `.venv/bin/python tools/slow_frames.py usa --level a05 --window --limit 18`. It shows how
   much of a frame is the renderer. The rest is the game's code, the toolkit and waiting.
2. `.venv/bin/python tools/speed.py usa a05 b01 --hz 1000` runs without waiting for the
   refresh. Far more than 60 frames means that only the pacing is wrong, and the stutters
   below are the same problem. Less than 60 means that the Mac has too much to do.
3. In that case `sample the-found-expedition 10` shows where the threads spend their time.
   Look at the trapped hardware registers early: every access goes through a signal there,
   and a page is 16 KB instead of 4, so more registers share a trapped one (patch 0010).
   That is a suspicion and not a finding.

`tools/slow_frames.py` has not run on a Mac before, and `tools/speed.py` may not have either.

## Next: the stutters

Players see stutters in the fight against the jaguar right after New Game, when the
camera turns. They are measured and not fixed:

```
python tools/slow_frames.py usa --window --limit 18 --seconds 60
```

| On an RTX 4080 with Vulkan, 60 seconds | |
|---|---|
| frames above 25 ms | 23 without a window, 27 with one |
| frames above 40 ms | none |
| of them with a new shader, pipeline or texture | none |
| time the renderer needs for such a frame | about 1 ms |
| frames a second, as the game counts them | 60 |

The slow ones last two refreshes of the screen, and the average is still right. So a
frame comes late and the next one right behind it: the cause is the pacing and not the
renderer. Why it comes late is not known yet. Places to look:

| Where | What it does |
|---|---|
| `RECOMP_FLIP_PACING`, set in `runtime/options.c`, used in the toolkit's `nv2a_pb_exec.c` | holds a finished frame until the vertical blank |
| `RECOMP_VBLANK`, `RECOMP_VBLANK_HZ`, patch 0004 | when the vertical blank comes |
| `runtime/window.c` | when the window shows a frame |

The German and the European disc run at 50 Hz and need the same measurement. Leave out
`--pictures` while measuring: reading a picture back makes a slow frame of its own.

The very first run on a computer has not been measured. The driver then knows none of our
pipelines, and shaders are made at the moment they are needed. Keeping a list of them and
making them at the start would help there, if the measurement says so.

## After that

1. Fixes to how the game plays, each with a switch of its own, so that the original stays
   available. The first: Harry turns round at once. The delay is the original's, our
   way from the stick to the game has none (`runtime/gamepads.c`). Hooks are the base
   ([architecture.md](architecture.md#one-program-a-library-per-disc)); a list of such
   fixes with name, setting and addresses for each disc does not exist yet.
2. The rest of the preparation in C: reading and unpacking the disc, sorting the code,
   `tools/prepare.py` and `tools/library.py`. Then the packages need no Python.
3. Choice of monitor and resolution.

## Good to know

- A fix in `recomp/`, a seed or a patch does not reach players who have prepared their disc
  already, unless `GAME_LIBRARY_INTERFACE` is raised
  ([the table](architecture.md#one-program-a-library-per-disc)).
- Every push to `main` replaces the nightly build, and launchers on that channel offer it.
- A program that an installer starts gets no arguments. Tests that go that way also set
  `LOCALAPPDATA` and `XDG_DATA_HOME` to a scratch folder, or they end up in a player's.
- Nothing else may run while a time is measured.
