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
| Even frames on Windows, RTX 4080 at 60 Hz | `tools/slow_frames.py usa --window --limit 18`: Vulkan 3599 of 3599 frames one blank apart, Direct3D 12 3595, with one new shader of 47 ms |
| "Found Expedition" in the options, between HUD and Controls | pictures on all three discs, from the main menu and the pause menu |
| Log levels, also changed while the game runs | a start through the launcher with `FE_LAUNCHER_SCRIPT`, the level changed by `set:log-level` |

## Not tested

- An update from GitHub itself, up to the installed new version. Only the question
  whether there is one was asked for real.
- The last page of the Windows installer on a screen. The strip with the wrong piece of
  the map should be gone, but the pictures of `tools/installer_test.py` never showed it.
- Discord with the real app.
- A first start with a disc from the packages on Linux and macOS, and playing a level
  on Linux.
- Saved games straight from a real Xbox or PlayStation 2.

## Next on a Windows PC

Only what needs hands and eyes is left:

| What | How to see it |
|---|---|
| Borderless and Full screen | both in the settings and with F11, also with two monitors and when another program comes to the front |
| an update leaves the shortcut on the desktop in its place | the first update from a build with this change to a newer one |
| Harry turns round at once | by playing, above all at the edge of a cliff |
| sharp icons in the task bar | by looking, at 100 % and 150 % scaling |
| the torch lights nothing in a dark cave | reported on Discord, with Vulkan, and F10 does not change it: so it is the plain renderer, not an improvement. Recorded in `c09` with the owner taking the torch out and putting it away ([game-notes.md](game-notes.md#harry)): the pieces it should light are drawn, but nearly black. Most likely an instruction of that vertex program comes out wrong in `vertex_shader.c`, one that works out the distance to the torch in c10 and its fading. Next: its program from `shaders.bin`, taken apart, against what the GLSL makes of it. A run without a player never lit the torch; a player has to take it out |
| `[ICALL] target 0x00000000` in `a05` | once, in a visit of `tools/levels.py usa` with `--play 4`; fine when visited again. `050BF177` ("0-Characters", a test room of the developers that play never reaches) stops at 0 fps after the same message every time |

The release itself is the skill `release` ([development.md](development.md)).

## Next on a Mac: the graphics card

The frame rate in the log was wrong on Linux and macOS: it counted processor time (patch
0014). What was read as 30 frames a second in `a05` are 60. Without waiting for the blank
the processor has plenty left.

The card has not. In the fight after New Game, in a window of the usual size, the renderer
waits for it: 302 frames in 40 seconds took longer than 18 ms, with waits of 6.7 seconds
together. With `--render-scale 2` there is no wait at all.

Worked out from the code, not measured: that window is drawn with 3840x2880 pixels and 4
samples each, which makes 177 MB for the colours of a surface and more for its depth. Every
pass loads and stores all of it (`commands_pass()`), and the finished picture is made in a
pass of its own that loads and stores once more (`surface_picture()`). The scene and the
back buffer together move more than 1 GB a frame, about 80 GB a second of the 120 an M4 has.

| To try | Why it is safe |
|---|---|
| make the finished picture at the end of the drawing pass | nothing changes but the order |
| not to store the samples of a surface that the game clears or covers in the next frame anyway | if the guess is wrong, `fill_samples()` makes them from the picture again |
| a lower limit for the resolution "Screen" on a Mac | for the owner to decide, once the two above are measured |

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

## The first run

Measured on an M4, the first frame of the first level:

| Start | Stands still for |
|---|---|
| the very first, and the system knows none of the shaders | 0.8 s, for 14 shaders of about 50 ms |
| a later one, and the system has forgotten them, as after a new driver | not at all |
| a later one | not at all, 50 ms before |

On Windows with an RTX 4080, the driver meeting every shader for the first time (`FE_GPU_FRESH`):

| Start | Stands still for |
|---|---|
| the very first, Vulkan | 70 ms in the first frame of the level, for 15 shaders |
| the very first, Direct3D 12 | 0.55 s there, and 0.18 s in the title, as every shader goes through Microsoft's compiler |
| a later one | not at all: 51 shaders and 148 pipelines, all that 90 levels needed, are made ahead in 0.15 s with Vulkan and 0.5 to 1 s with Direct3D 12 |

The list in `shaders.bin` does that ([architecture.md](architecture.md#shaders-ahead-of-the-game)).
For the very first start two ways were tried and brought nothing: the vertex programs in
`default.xbe` are not the ones the game uses, and in its memory they appear in the same
moment in which they are needed.

## After that

1. More fixes to how the game plays. The first one, Harry turning round at once, is there
   with its switch; how to add another is in [architecture.md](architecture.md#fixes).
2. The rest of the preparation in C: reading and unpacking the disc, sorting the code,
   `tools/prepare.py` and `tools/library.py`. Then the packages need no Python.
3. Choice of monitor, and of resolution and refresh rate for full screen.

## Good to know

- A fix in `recomp/`, a seed or a patch does not reach players who have prepared their disc
  already, unless `GAME_LIBRARY_INTERFACE` is raised
  ([the table](architecture.md#one-program-a-library-per-disc)).
- Every push to `main` replaces the nightly build, and launchers on that channel offer it.
- A program that an installer starts gets no arguments. Tests that go that way also set
  `LOCALAPPDATA` and `XDG_DATA_HOME` to a scratch folder, or they end up in a player's.
- Nothing else may run while a time is measured.
