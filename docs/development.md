# Development

The rules for changes are in [CONTRIBUTING.md](../CONTRIBUTING.md).

## Setup

You need your own disc of the Xbox game as an image: the German, the
European or the US one, or several. Put the `.iso` files into `orig/`, where they can
lie side by side: `make run GAME=usa` picks one.

```
git clone --recurse-submodules https://github.com/fthomys/the-found-expedition.git
cd the-found-expedition
make deps
```

`make deps` (`tools/deps.py`) recognises the system and installs the rest;
`python tools/deps.py --list` only shows what it would do.

| System | Needed before | What it installs |
|---|---|---|
| Windows | Python 3.10 or newer, GNU Make, Visual Studio 2022 or newer with "Desktop development with C++" and "C++ Clang tools for Windows" | the Python package `capstone`; says so if a part of Visual Studio is missing |
| Linux | Python 3.10 or newer, GNU Make, Git | the compilers, CMake, Ninja and the headers for the toolkit and SDL3, as far as they are missing, with the package manager of Debian, Ubuntu, Fedora or Arch; `capstone` in `.venv`, and a newer CMake there if the system's is older than 3.28 |
| Read-only Linux: Aurora, Bazzite, Silverblue, SteamOS, openSUSE Aeon and others | Distrobox; many bring it along, Silverblue does not | only `capstone` in `.venv` if every package is there already; otherwise a container `the-found-expedition` with the packages of Fedora, and `make` and `make run` then work in it by themselves |
| macOS | Xcode's command line tools, Python 3.10 or newer, Homebrew | CMake, Ninja and OpenSSL; `capstone` in `.venv`. The build takes OpenSSL from Homebrew's link in `opt/`, which a Homebrew update leaves in place |

Without GNU Make on the system, `python3 tools/deps.py` does the same as
`make deps`.

The graphics card needs a driver for Vulkan, Direct3D 12 or Metal. On Linux
the game runs up to the menu, on a Mac with Apple silicon it shows the films and
the menu and loads levels; the
[roadmap](roadmap.md#4-linux-and-macos) says what is still missing.

## Building

```
make                      # translate every disc in orig/ and build
make GAME=usa             # one version
make launcher             # only the program, and open its launcher on this checkout
make JOBS=6               # fewer compilers at once, when memory runs short
make PRESET=abi-check     # checks stack and registers at every guest call, slow
make translate            # the translator, then only the C code, in gen/
make report               # the numbers for coverage.md
make check                # dashes, dead links, files of the game
make clean                # build/, and clean-gen for gen/
```

The first build downloads SDL3, glslang and SPIRV-Cross
(`cmake/Dependencies.cmake`).

While it translates, each version has a line with the step, the time and what
recomp is doing; from the second time on it also says how long the step
took last time. The full log is `gen/<version>/recompile.log`.

`make` calls `tools/recompile.py` and `tools/build.py`, which work without
it as well; `recompile.py` needs `recomp`, which `build.py --program` builds. `build.py`
finds Visual Studio by itself, so any shell will do. It
makes the program, `build/<preset>/bin/the-found-expedition`, with the system's
compiler, and with `recomp compile` a library with the code of each disc,
`gen/<version>/game.dll` (`.so`, `.dylib`), with clang. Three quarters of the cores
are used unless `JOBS` says otherwise.

On a 16-thread machine, translating all three versions takes half a minute. The generated code is 114 MB of C per version, and compiling it takes 50
seconds. After a new hook in `runtime/manual_<version>.c` only the sorting runs again,
14 seconds, and the file with the hooked function is compiled. A change elsewhere in
`runtime/` takes seconds.

`recomp prepare` does all of it for one disc image and prints how far it is, for the
launcher ([architecture.md](architecture.md#translating)). With `--home DIR` the disc
and the code go into another folder:

```
build/release/bin/recomp prepare "path/to/disc.iso" --home build/runs/home
```

## Packages

The program is the same with and without a disc. The CI (`.github/workflows/build.yml`)
builds it with `build.py --program` with every push, through ccache, which keeps per
system what the run before compiled; starts it with `--help`, checks the sound mixes
with `sound-check`, and packs it with `tools/package.py`:

| System | Packages |
|---|---|
| Windows x86_64 | installer from Inno Setup (`packaging/windows/installer.iss`) and a zip |
| Linux x86_64 and arm64 | AppImage and tar.gz, built on Ubuntu 22.04 for an old glibc |
| macOS arm64 | the app in a DMG and a zip for macOS 11 or newer, signed only ad hoc. `dmgbuild` makes the DMG |

Beside the program lies the folder `translator` with everything that prepares a disc,
so that a player installs nothing. `tools/translator.py` puts it together: `recomp`, the
toolkit's headers the libraries are compiled with, `config/`, `runtime/library/`, the
hooks in `runtime/manual_*.c`, and clang with lld from llvm-mingw, by address and
checksum in that file; a new version of it is a change there. Nothing is written into
the folder later.

There is no disc on the CI. Instead `translator.py --check` has `recomp` take a program of
five bytes apart and translate it, compiles a library of a few lines with
`recomp compile` and the packed clang, and has the packed program run it
(`--test-library`). To try a package here without a download:

```
python tools/package.py test --clang DIR --out build/package
```

`tools/install_compare.py` unpacks zips that `package.py` made and has each prepare every
disc in `orig/` as the launcher does, one after the other, on a desktop nobody sees. It
compares their size, the time of each step, the C code, the objects, and whether the game
runs with each library:

```
python tools/install_compare.py build/old/the-found-expedition-test-windows-x86_64.zip dist/the-found-expedition-test-windows-x86_64.zip
```

Every push to `main` replaces the pre-release `nightly`; a tag `v*`
makes a release and posts it in `#tfe-releases` on Discord, through the webhook in the
secret `DISCORD_RELEASES`; a pre-release, with a hyphen such as `v1.1.0-rc1`, is not posted.

The notes of a release are the version's section of [CHANGELOG.md](../CHANGELOG.md) and
then `packaging/release-notes.md`. A tag whose version has no section stops the CI before it
builds; only a pre-release needs none. `python tools/release_notes.py v1.0.0` prints them
before the tag. For Claude Code the whole way is the skill `release`
(`.claude/skills/release/SKILL.md`).

On Linux and macOS OpenSSL is built in (`-D FE_STATIC_OPENSSL=ON`).
No game file ever goes there. The icons in `assets/` are drawn by `tools/icons.py`, the
pictures for the installer and the disk image by `tools/package_art.py`. Both need Pillow
and numpy; the build only reads the files.

`tools/installer_test.py` tries the Windows installer. It builds harmless copies, goes
through every page in English and German on a desktop nobody sees, takes pictures of them
in `build/installer-test`, and measures the installation with and without the window. A
message box or a missing file is an error.

## Running

```
make run GAME=germany ARGS="--window-size 3 --anti-aliasing 8"
```

Without `--game` the program opens its [launcher](launcher.md).

| Option | Meaning |
|---|---|
| `--home DIR` | where the launcher keeps discs and translated code; default the folder of `--user-dir` |
| `--game DIR` | the unpacked disc, the folder with `default.xbe` |
| `--library FILE` | the translated code of that disc; default `gen/<version>/game.dll` (`.so`, `.dylib`) |
| `--user-dir DIR` | [saved games](architecture.md#saved-games), settings and logs; default `%LOCALAPPDATA%\The Found Expedition`, `~/Library/Application Support/The Found Expedition` or `~/.local/share/the-found-expedition` |
| `--headless` | no window |
| `--mute` | no sound |
| `--shots DIR` | save the picture once a second |
| `--dump-threads N` | print the call stack of every thread every `N` seconds (Windows) |
| `--gpu NAME` | `vulkan`, `direct3d12` (Windows) or `metal` (macOS); default Vulkan where there is one |
| `--software` | draw on the CPU with the toolkit's renderer, a few frames a second (Windows) |

The settings of the player are in `settings.ini` in the user folder
(`runtime/settings.c`) and take effect while the game runs. Each is an option as
well, which then counts for this run only:

| Setting | Default | Meaning |
|---|---|---|
| `--window-size N` | 2 | height of the window, 1 to 8 times 480 |
| `--fullscreen N` | 0 | 1 for a borderless window as large as the screen, 2 for full screen; F11 or Alt+Enter switches between the window and the one used last |
| `--original-picture N` | 0 | 1 for the picture of the Xbox, whatever the rest says; F10 switches |
| `--widescreen N` | 1 | the world fills a window that is wider than 4:3; 0 keeps 4:3 |
| `--render-scale N` | 0 | the picture is drawn 1 to 8 times larger than on the Xbox; 0 for as large as the window |
| `--anti-aliasing N` | 4 | smooth edges with 2, 4 or 8 samples a pixel, leaves and grass included; 1 is off |
| `--anisotropy N` | 16 | textures stay sharp at an angle, 2 to 16; 1 is off |
| `--quick-start N` | 1 | straight to the title screen; 0 shows the legal notice, the logos and the film first |
| `--quick-turn N` | 0 | 1 and Harry turns round at once while he walks or stands |
| `--sound-mode N` | 0 | 1 stereo, 2 surround 5.1, 3 Pro Logic II, 4 mono; 0 gives surround to a device with six channels or more and to headphones with Windows' spatial sound on (Dolby Atmos for Headphones, Windows Sonic), stereo to the rest. Surround on fewer than six channels without spatial sound plays as stereo. The console tells the game the same |
| `--texture-packs N` | 1 | 0 draws the game's own textures where a [pack](architecture.md#texture-packs) has a picture, 1 all packs, any other number the pack with that key |
| `--write-textures N` | 0 | 1 writes every texture the game shows to `Textures of the game/` in the user folder, once each, as PNG |
| `--button-pictures N` | 0 | the buttons in the hints: 1 original, 2 Xbox (LB, RB, LT, RT), 3 PlayStation, 4 Nintendo; 0 follows the controller on port 1 |
| `--detail N` | 1 | detail in the distance: 1 more, 2 most (a third more draws in `a05`); 0 as on the Xbox |
| `--sharpen N` | 1 | sharpens the world, 2 more; 0 is off ([architecture.md](architecture.md#effects-on-the-picture)) |
| `--bloom N` | 0 | bright parts of the world glow, 1 soft, 2 strong |
| `--colors N` | 0 | stronger colours, 1 richer, 2 vivid |
| `--reverb N` | 1 | reverb on the sound effects in the shape of the place, 2 stronger; 0 as on the Xbox |
| `--run-speed N`, `--jump-height N`, `--camera-distance N` | 0 | 1 and 2 scale the developers' values for running, jumping and the camera's distance |
| `--fall-damage N` | 0 | 1 less, 2 none |
| `--frame-rate N` | 0 | frames a second: 0 the disc's 50 or 60, else 60 to 1000, where 1000 is Unlimited. `tools/pace.py` checks the game's speed at each |
| `--vsync N` | 1 | 0 shows each picture at once, which can tear |
| `--cheat-outfit N` | 0 | the game's cheats: 1 Nicole, 2 native, 3 Harry of 1982 |
| `--cheat-speed N` | 0 | game speed 1 slow, 2 very slow, 3 fast |
| `--cheat-canteen N`, `--cheat-hyperpunch N`, `--cheat-stink-bombs N`, `--cheat-atari N` | 0 | 1 turns the cheat on; Atari: Pitfall! and Pitfall II in the main menu |
| `--show-frame-rate N` | 0 | 1 shows at the top left of the game the frames a second with the mean and the longest frame time, the picture, and what the renderer did in the last second; F3 switches |
| `--log-level N` | 3 | what the [launcher's log](launcher.md#the-log) keeps: 1 trace, 2 debug, 3 info, 4 warn, 5 error |
| `--graphics N` | 0 | 1 for Vulkan, 2 for Direct3D 12; 0 chooses, Vulkan first. If the chosen one does not work, the other is taken. `--gpu` wins over it |

Any `RECOMP_*` variable of
[the toolkit](../xboxrecomp/docs/runtime/environment-variables.md) set in
the environment wins over the program's own defaults.

## Testing

`make test` runs every built version without a window and prints how it
ended, the warnings by frequency and the crash if there was one. Tools that ask for a
version take the disc the player plays (`disc` in `settings.ini`) when none is named first,
else the first one in `orig/`. Log,
saves and a picture a second are in `build/runs/<version>/`.

`python tools/effect_pictures.py` puts each level of sharpening and bloom side by side in
`build/effects-sharpen.png` and `build/effects-bloom.png`, from one run each.
`python tools/tweaks.py` lists the developers' values the game registers, with their
addresses. `python tools/buttons.py` puts the disc's button pictures and the ones the program makes
side by side in `build/buttons-all.png`, with the code the game uses
(`tools/button_sheet.c`).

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

`tools/compare_stages.py` runs our translator (`recomp/`) and the toolkit's stages it
replaces on every disc and compares their files, which have to be the same. Both also
unpack every image in `orig/`. It belongs
to every change in `recomp/` and to every update of the toolkit.

`tools/discord_test.py` checks what the game tells Discord, on all versions at once. It
stands in for the Discord app on a pipe that `FE_DISCORD` names, so nobody's profile
changes. Without a window and without that variable the game never looks for Discord.

`tools/compare_options.py` shows the same place with different options of the
program, at the size it was drawn:

```
python tools/compare_options.py usa a05 "--original-picture 1" "--render-scale 3" --crop 180,20,120,110
```

`tools/speed.py` runs two builds of the program in turns and compares frame rate and
processor time:

```
python tools/speed.py usa a05 --against build/old/the-found-expedition.exe --hz 1000
```

`tools/slow_frames.py` finds stutters. It fights the jaguar at the start of a new game,
turns the camera all the time and lists every frame that took too long with the shaders,
pipelines and textures it made. `FE_SLOW_FRAMES=25` does the same in any run, for frames
above 25 ms. After that it says how evenly the frames follow each other, from
`FE_FRAME_TIMES=FILE`:

```
python tools/slow_frames.py usa --window --limit 18
```

| Line of `FE_FRAME_TIMES` | When |
|---|---|
| `g` | the game's loop is done with a frame |
| `d` | the renderer hands a frame over |
| `s` | the window gives it to the screen |

Behind the letter are the beginning and the end in milliseconds and the number of
vertical blanks so far. With an even rhythm every frame is one blank after the last.

`tools/turning.py` reverses the stick while Harry runs and measures how long he needs to
face the other way and to run there, without and with the fix `quick-turn`:

```
python tools/turning.py usa
```

Buttons are pressed with the toolkit's `RECOMP_PAD_SCRIPT`, such as
`--env "RECOMP_PAD_SCRIPT=6000:start,10000:down"`. The title screen is there two
seconds after the start; with `--quick-start 0` the films come first, which takes
more than half a minute.

`tools/compare_pictures.py 60 70` puts the pictures of all versions at these
seconds into one file. `tools/show_code.py usa 14F790` prints the machine code
of a function, and with `--refs` who uses an address.

`FE_GPU_DEBUG=1` turns on SDL's checks and, where they are installed,
Vulkan's validation layers, and prints how long each shader took.
`FE_GPU_FRESH=WORD` changes every shader with Vulkan and on a Mac, so that a run meets them as
on the very first start; take another word each time.
`FE_GPU_SURFACES=DIR` saves everything the game draws into, such as shadow
textures, together with each picture of `--shots`, and `FE_GPU_BATCHES=FILE`
lists what the frame after it draws, with its textures, matrices, blending, alpha test and
stencil. `tools/vertex_program.py` shows a vertex program of `shaders.bin` by the name that
list gives it. Pictures are saved in the
game's size, with `FE_GPU_FULL_SHOTS=1` as large as they were drawn.
`FE_HIDE_WINDOW=1` with `--window` goes through everything a window does without
showing it.

Sound can be judged without a speaker:

```
python tools/run.py usa --env RECOMP_AUDIO_WAV=build/runs/usa.wav
python tools/sound.py build/runs/usa.wav --picture   # loudness, holes, spectrogram
```

`RECOMP_AUDIO_WAV` records the stereo the toolkit hands over. `FE_SOUND_WAV`
records what `runtime/sound_mix.c` made, in the channels of the sound mode and
before any muting; `tools/sound.py` shows each channel, and with `--matrix` a
recording in Pro Logic II as a passive decoder hears it. `build/release/bin/sound-check`
(`tools/sound_check.c`) puts test tones on each speaker and checks every mix; the CI
runs it on every system.

The pictures show the game's artwork: look at them, never commit them.

To look at a place in the game, or to find a fault there:

| Tool | What it does |
|---|---|
| `tools/visit.py` | opens the game in a window at a level, for a person to look; `--give torch`, `--pack Remaster`, `--record` |
| `tools/call.py` | sends calls to that game, such as `HarryAddInventoryItem:tnt`; `--keep NAME` saves the frame of now |
| `tools/frame_diff.py` | which draws one frame has that another has not |
| `tools/level_info.py` | the titles of the levels, and what their data names |
| `tools/menu_pictures.py` | pictures of the menus, button by button from the title |
| `tools/first_start.py` | what shaders new to the driver cost, and making them all ahead |
| `tools/log_test.py` | the log levels, through the launcher |

For Claude Code, `.claude/skills/` holds the ways through: `visit` takes someone to a place
in the game, `render-bug` finds a graphics fault, `measure` measures stutters and shaders,
and `release` makes a release.

## When it stops

| The log says | Meaning | What to do |
|---|---|---|
| `[ICALL] Failed to resolve VA` | a call to code the analysis did not find | `tools/run.py <version> --seeds` adds it to `config/<version>.seeds.json`, then `make` |
| `start routine ... not found in dispatch` | the same for a thread | the same |
| `[ICALL] target ... is not code` | a null or broken function pointer | find who should have set it: `RECOMP_WATCH=<address>` |
| `[UNIMPL]` | an instruction without translation was reached | check that it is code at all, then report it to the toolkit |
| `[CRASH]` | a bad memory access, with guest function and call chain | look the function up in `gen/<version>/analysis/disasm/asm/` |
| `the game library has no hook at` | `runtime/manual_<version>.c` has a hook the library was made without | `make` |
| nothing more | the game waits for something | `tools/run.py <version> --threads 10` shows where every thread stands |

On Linux there is no `--dump-threads` yet, `gdb` shows the stacks instead. The
toolkit answers hardware registers through `SIGSEGV`, and its memory layout
fails without ASLR, so tell it `handle SIGSEGV nostop noprint pass` and
`set disable-randomization off` before `run`.

An address belongs into a seed file only if a run called it or the
disassembly shows a function there. Data seeded as code cuts real
functions apart.
