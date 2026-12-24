# Testing

`make test` runs every built version without a window and prints how it
ended, the warnings by frequency and the crash if there was one. Log,
saves and a picture a second are in `build/runs/<version>/`.

Every tool says at its top how it is called. The ones that ask for a version take the
disc the player plays (`disc` in `settings.ini`) when none is named, else the first one
in `orig/`. The pictures show the game's artwork: look at them, never commit them.

## Tools

| To | Tool |
|---|---|
| run the game without a window | `run.py`, below |
| visit all 90 levels | `levels.py`, below |
| do a list of things in a level, with pictures | `walk.py`, below |
| see every page of the menus | `menu_pictures.py`: button by button from the title |
| put pictures of several runs into one file | `compare_pictures.py 60 70`: those seconds of every version |
| see one place with different options | `compare_options.py`, `effect_pictures.py` for sharpening and bloom |
| see the button pictures side by side | `buttons.py` into `build/buttons-all.png`, and the keys into `build/keys.png`, with the code the game uses (`tools/button_sheet.c`) |

| To measure | Tool |
|---|---|
| stutters | `slow_frames.py`, below |
| two builds against each other | `speed.py`: they run in turns; frame rate and processor time |
| the game's speed at high frame rates | `pace.py` |
| whether films run evenly | `films.py`, at each frame rate; `--start` for the logos and the film before the title |
| what shaders new to the driver cost | `first_start.py`, and making them all ahead |
| how long Harry takes to turn round | `turning.py`, without and with the fix `quick-turn` |
| whether Harry gets his controls back after he set an explorer free | `explorer.py`, on several discs side by side; `--speed 200` makes the explorer fall out of the camera's reach, where the original hangs |
| the sound | `sound.py`, below |
| whether the music goes on | `music.py`; with `--jobs 9 --threads 12` on a computer with more to do than processors, where faults between threads show |

| To check | Tool |
|---|---|
| a commit | `check.py`: dashes, links, files of the game |
| `recomp/` | `compare_stages.py`: our translator and the toolkit's stages it replaces have to write the same files for every disc, and unpack every image alike. It belongs to every change in `recomp/` and every update of the toolkit |
| Discord | `discord_test.py`: stands in for the Discord app, so nobody's profile changes |
| the keys and buttons a player can change | `build/release/bin/controls-check` (`tools/controls_check.c`), which every build runs; with `--controllers` it lists what is connected, which signs it gets and how many paddles arrive, with `--press 60` what is pressed on them for a minute |
| the keyboard, the mouse and a controller's buttons | `keys_test.py`: presses the keys in a level and reads what Harry did from the game's memory; `--only sling throw` for a part of it, several discs side by side |
| playing by touch | `touch_test.py`: puts fingers on the places of the buttons and reads what Harry did, without a phone; `--only sling atari` for a part of it, several discs side by side |
| the launcher | [its own page](../launcher/testing.md), `log_test.py` for the log levels, `update_test.py`, `remaster_test.py`, `packs_test.py` |
| `recomplauncher.json` | `recomplauncher_test.py`: sets a disc up and plays as RecompLauncher does ([recomplauncher.md](../launcher/recomplauncher.md)) |
| packages and the installer | `install_compare.py`, `installer_test.py` ([packages.md](packages.md)) |

| To find something in the game | Tool |
|---|---|
| look at a place oneself | `visit.py`: opens the game in a window at a level; `--give torch`, `--pack Remaster`, `--record` |
| change something in that game | `call.py`: sends it calls such as `HarryAddInventoryItem:tnt`; `--keep NAME` saves the frame of now |
| compare the draws of two frames | `frame_diff.py`, and `vertex_program.py` for a vertex program one of them names |
| read machine code | `show_code.py usa 14F790`, with `--refs` who uses an address |
| find a function in the other versions | `find_same.py germany 0x36B930` |
| find functions the analysis missed | `find_seeds.py` |
| read the disc's data | `level_info.py`, `quick_data.py`, `resource_names.py`, `script_functions.py`, `tweaks.py` ([game notes](../game-notes/README.md)) |

For Claude Code, `.claude/skills/` holds the ways through: `visit` takes someone to a place
in the game, `render-bug` finds a graphics fault, `measure` measures stutters and shaders,
and `release` makes a release.

## A run

```
python tools/run.py germany --seconds 120            # stops earlier if the game ends
python tools/run.py usa --until "Failed to resolve"  # stop at the first matching line
python tools/run.py usa --env RECOMP_WATCHDOG_SECS=20
python tools/run.py usa --window                     # with the window
```

`--call` calls a function of the game's scripts at a given time, counted in
milliseconds from the start. That reaches a level or a menu without playing
up to it:

```
python tools/script_functions.py usa Level              # names, parameters, addresses
python tools/resource_names.py usa Levels               # names of the levels
python tools/run.py usa --call 60000:LoadLevel:b01 --call 90000:StartSaveUi
```

`--call 60000:set:render-scale:3` changes a setting instead, as the player
would.

`--call 60000:key:w+space:1500` holds keys, by SDL's names with `_` for a space or as `mouse-left` and `wheel-up`,
`mouse:200:0` moves the mouse and `point:0.36:0.4` puts its pointer somewhere in a menu. They go through the window's
events as real ones do.

Buttons are pressed with the toolkit's `RECOMP_PAD_SCRIPT`, such as
`--env "RECOMP_PAD_SCRIPT=6000:start,10000:down"`. The title screen is there two
seconds after the start; with `--quick-start 0` the films come first, which takes
more than half a minute.

## In the levels

`LoadLevel` does nothing before a game has been started from the menu.
`tools/levels.py` takes care of that and visits all 90 levels by itself. It
reports crashes, hangs, the frame rate and everything the log complains
about, with a picture of each level:

```
python tools/levels.py usa                      # all, four programs at once
python tools/levels.py germany a05 b01 --jobs 1 # only these
```

`tools/walk.py` does a list of things in a level and takes pictures on the way,
such as opening the notebook. It can also read and change the game's memory:

```
python tools/walk.py usa a05 shot press:start shot press:down shot
python tools/walk.py usa a05 peek:46D180:5D58 poke:411464:3FE38E39 wait:2 shot
```

`tools/compare_options.py` shows the same place with different options of the
program, at the size it was drawn:

```
python tools/compare_options.py usa a05 "--original-picture 1" "--render-scale 3" --crop 180,20,120,110
```

## Stutters

`tools/slow_frames.py` fights the jaguar at the start of a new game, turns the camera all
the time and lists every frame that took too long with the shaders, pipelines and textures
it made. After that it says how evenly the frames follow each other:

```
python tools/slow_frames.py usa --window --limit 18
```

It reads the file of `FE_FRAME_TIMES`, one line each time something is done:

| Line | When |
|---|---|
| `g` | the game's loop is done with a frame |
| `d` | the renderer hands a frame over |
| `s` | the window gives it to the screen |
| `f` | a film has its next picture, which `films.py` reads |

Behind the letter are the beginning and the end in milliseconds and the number of
vertical blanks so far. With an even rhythm every frame is one blank after the last.

## Sound

Sound can be judged without a speaker:

```
python tools/run.py usa --env RECOMP_AUDIO_WAV=build/runs/usa.wav
python tools/sound.py build/runs/usa.wav --picture   # loudness, holes, spectrogram
```

`RECOMP_AUDIO_WAV` records the stereo the toolkit hands over, `FE_SOUND_WAV` what
`runtime/sound_mix.c` made. `tools/sound.py` shows each channel, and with `--matrix` a
recording in Pro Logic II as a passive decoder hears it. `build/release/bin/sound-check`
(`tools/sound_check.c`) puts test tones on each speaker and checks every mix; the CI
runs it on every system.

## Environment

| Variable | What it does |
|---|---|
| `FE_CALLS=FILE` | calls of the game's script functions, which `--call` of the tools writes |
| `FE_HIDE_WINDOW=1` | goes through everything a window does without showing it, in the game and the launcher |
| `FE_GPU_NO_BLOCKS=1` | decodes DXT textures before the upload, as on a phone whose graphics card cannot read them |
| `FE_GPU_RESOLVE_IN_PASS=1` | the pass that draws makes the picture of its samples, as on Android |
| `FE_GPU_DEBUG=1` | SDL's checks and, where they are installed, Vulkan's validation layers; prints how long each shader took |
| `FE_GPU_FRESH=WORD` | changes every shader with Vulkan and on a Mac, so that a run meets them as on the very first start; take another word each time |
| `FE_GPU_SURFACES=DIR` | saves everything the game draws into, such as shadow textures, with each picture of `--shots` |
| `FE_GPU_BATCHES=FILE` | lists what the frame after such a picture draws, with its textures, matrices, blending, alpha test and stencil |
| `FE_GPU_FULL_SHOTS=1` | pictures as large as they were drawn, not in the game's size |
| `FE_SLOW_FRAMES=25` | lists the frames above 25 ms and what they did |
| `FE_FRAME_TIMES=FILE` | when each frame came, see above |
| `FE_SOUND_WAV=FILE` | records the sound in the channels of the sound mode, before any muting |
| `FE_DISCORD=PIPE` | a stand-in for the Discord app. Without it and without a window the game never looks for Discord |
| `FE_LAUNCHER_SCRIPT=FILE` | [drives the launcher](../launcher/testing.md) |
| `FE_UPDATE_URL`, `FE_UPSCALER_URL` | stand-ins for GitHub and for the downloads of the remaster |
| `FE_USER_DIR`, `FE_LAUNCHER_HOME` | as `--user-dir` and `--home`, set by an [update](../launcher/updates.md) |
| `FE_HOME`, `FE_CLANG` | for `recomp` ([translating.md](../architecture/translating.md#when-a-stage-runs-again)) |

The toolkit has [its own](../../xboxrecomp/docs/runtime/environment-variables.md).
