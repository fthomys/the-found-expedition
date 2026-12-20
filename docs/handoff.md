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
| Harry turns round at once with `quick-turn`, on all three discs | `tools/turning.py`: he faces the other way in the same frame instead of after 180 ms |
| The three pages of settings | pictures of the launcher in both languages and of the notebook on the German and US disc |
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

## Next on a Mac: the graphics card

The frame rate in the log was wrong on Linux and macOS: it counted processor time (patch
0014). What was read as 30 frames a second in `a05` are 60. Without waiting for the blank
the processor has plenty left.

The card has not. In the fight after New Game, in a window of the usual size, the renderer
waits for it: 302 frames in 40 seconds took longer than 18 ms, with waits of 6.7 seconds
together. With `--render-scale 2` there is no wait at all. To find out: which resolution and
how much anti-aliasing an M4 can take, and whether the render passes store more than they
have to.

## The stutters

Fixed in the toolkit, measured on an M4 with the fight against the jaguar, 40 seconds,
`--window --limit 18 --arg=--render-scale --arg=2`:

| US disc | before | after |
|---|---|---|
| frames above 25 ms | 73 | 3 |
| frames that stayed for two blanks | 80 | 1 |

There were two faults. The game may send two frames at once, and the GPU drew both in the
same blank and then held the second for two (patch 0013). And the hold counted from zero
instead of from the blank a frame began in, so that the game made up for every blank it had
missed, without any pacing (patch 0012). The German disc has 4 frames above 25 ms at 50 Hz.

Still to do: the same measurement on Windows, where the stutters were reported.

## Next: the first run

Measured on an M4 with a program whose shaders the system did not know yet: the first frame
of the first level makes 15 shaders and stands still for 0.8 seconds. Each takes about 50 ms.
From the second start on the same frame takes 50 ms, and the 15 shaders 30 ms of that.

A list of them, kept in the user folder and worked off while the title is shown, would take
care of every start but the first. For the first one the list would have to come with the
program, and it would hold vertex programs of the game, which must not be published. It could
be made while a disc is prepared. Not measured: Windows with the driver's cache emptied.

## After that

1. More fixes to how the game plays. The first one, Harry turning round at once, is there
   with its switch; how to add another is in [architecture.md](architecture.md#fixes).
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
