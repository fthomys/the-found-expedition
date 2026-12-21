# Launcher

Started without `--game`, the program opens its launcher. It takes the
image of the player's disc, has it prepared on their computer, and starts
the game. It comes first at every start.

| In the program | Made on the player's computer |
|---|---|
| the launcher, its fonts, the runtime | `orig/<version>/`, the unpacked disc |
| nothing of the game | `gen/<version>/`, the translated code and the game library |

The disc image is not needed any more afterwards.

## Where everything is

| System | User folder |
|---|---|
| Windows | `%LOCALAPPDATA%\The Found Expedition` |
| Linux | `~/.local/share/the-found-expedition` |
| macOS | `~/Library/Application Support/The Found Expedition` |

| What | Where in it |
|---|---|
| Saved games and their backups | `Saved games/` |
| Texture packs, each a folder of PNG files named after the game's textures ([architecture.md](architecture.md#texture-packs)) | `Texture packs/` |
| The game's textures as it shows them, written while `write-textures` is on | `Textures of the game/` |
| Settings of launcher and game | `settings.ini` |
| What the graphics card has to prepare, remembered from earlier starts; can be deleted at any time | `shaders.bin` |
| Log | [`the-found-expedition.log`](#the-log) |
| The upscaler and its models, downloaded for the [remaster](#the-remaster); can be deleted at any time | `Upscaler/` |
| The prepared discs | `orig/` and `gen/`, unless `--home DIR` names another place |

`--user-dir DIR` names another user folder.

## Pages

The window is an open notebook of 960x620 design pixels, shown 1.15 times as
large on the display's scale and never larger than the screen has room for. Its
size is fixed. Everything in it is drawn by `runtime/launcher/ui.c`: the paper and
the desk from noise, lines and rings as strokes of a pen, the writing in two
fonts that are built in. Nothing comes from the game.

| Page | What it holds |
|---|---|
| Welcome | what is needed, and choosing the disc image. Shown while no disc is ready |
| Discs | the prepared discs with their language and a cross at the chosen one: the one played last, else one in the launcher's language. Adding another, Play, the tools, the settings, the saved games, Discord. At the bottom of the left page, here and on Welcome, the way to GitHub. A newer version is a note taped in beside the entries under Play, and on Welcome under the title; the whole note installs it |
| New version | how much of it has arrived, Cancel |
| Tools | what is not a setting: preparing the chosen disc again, adding a disc, the textures, opening the user folder and the log, and in a package looking for a new version; one on offer is a line under it that installs it |
| Textures | the [remaster](#the-remaster), writing out every texture of the chosen disc with how far it is under it, opening the folders of the game's textures and of the texture packs |
| Remaster the textures | the model, the download, the test, the work and what went wrong, each in place of the one before |
| Saved games | the four places with level, percent, playing time and date; importing one, the backups, the folder |
| Which one | the saved games in a chosen file, or the backups. After that the places are shown to choose from, and what is there goes to the backups |
| Settings | leads to the four pages below. There the left page explains the row that is pointed at |
| Picture | from "Original" to "Best" and what is behind it, the texture pack, a window, borderless or full screen, the frame rate from Original to Unlimited, VSync, the frame rate at the top left of the game, the size of the window, Vulkan or DirectX 12 where both work |
| Sound | the sound mode: automatic, stereo, surround 5.1, Pro Logic II or mono |
| Controls | fixes to how Harry is steered, each with a row of its own, such as turning round at once |
| System | the quick start, the game on one's Discord profile, the [updates](#updates) in a package, the language, the level of the [log](#the-log) |
| Preparing | the step, the time left, Cancel |
| Error | what went wrong in plain words, the exact reason, and the log |

Under the title the left page says what the program is, a static recompilation of
Pitfall: The Lost Expedition for the Xbox; on the pages of the settings, what the setting
pointed at does stands there instead. The map below it shows the way to the treasure. Its red part is the
progress while a disc is prepared, and how far the newest saved game is on the
pages about them.

An entry is chosen with the mouse, or with Tab or the arrow keys and Enter;
the keyboard draws a ring around it. Escape goes back or quits. Enter starts
the game on the page with the discs.

The settings are the ones of the menu in the game and lie in the same
`settings.ini`, so a change in one shows in the other.

The texts are in `runtime/launcher/texts.h`, English and German side by
side. The window starts in the language of the system; a choice is kept as
`launcher-language` in `settings.ini`.

## Preparing a disc

The launcher runs `recomp prepare` with `--watch` and reads the lines it prints
([architecture.md](architecture.md#translating)). It finds `recomp` in the folder
`translator/bin` beside the program or in a Mac app's `Resources`, with a compiler of
its own ([development.md](development.md#packages)), or beside the program in the
checkout it was built in.

- Cancel and closing the window close its input, and it ends with
  everything it started. What it had finished is kept, so that the next time
  goes on from there.
- A disc counts as ready when its library and its `default.xbe` are there.
  Both get their names only once they are complete.
- When the game ends with code 3, its library does not fit the program any
  more, such as after an update. The launcher then makes it again by itself,
  says why, and starts the game after that. If it still does not fit, that is an
  error and not another round.

## Importing a saved game

The chosen file is only read. `runtime/saves.c` goes by its content, not by its
name:

| File | From |
|---|---|
| `save.dat` | an Xbox |
| `PitfallSave1`, `PitfallSave2` | a PlayStation 2, or a folder that PCSX2 uses as a memory card |
| memory card image, such as `Mcd001.ps2` | PCSX2 |
| `.psu` | a folder copied from a PlayStation 2's memory card |
| `.sav` | this program |

A saved game of one version of the disc goes on in the others.

## Starting the game

The game is the same program in a process of its own, with `--game`,
`--library` and `--user-dir`. The launcher hides while it runs and comes back
afterwards. A crash cannot take the launcher along, and the page then offers
the log.

## The log

`the-found-expedition.log` in the user folder, and the one of the start before
as `the-found-expedition-previous.log`. Every line has the time, its level and who wrote it:

| Who | What |
|---|---|
| `launcher` | the build, the system, the folders, where it looked for the translator, which discs are ready, what it started and how that ended, every error page |
| `prepare` | which translator and compiler, the free space, each step and how long it took, the whole text of an error |
| `game` | what the game prints |
| `update` | what GitHub offers, and how an update went |
| `remaster` | what is downloaded, the graphics card, how the test went and how fast, how many textures were made, what went wrong |
| `upscaler` | what Real-ESRGAN's program prints |

"Log level" on the page System, here and in the notebook, says what is kept. A change counts
at once, also while the game runs:

| Level | What it adds |
|---|---|
| Error | crashes, missing code, error pages. The version and the system are always there |
| Warn | what did not work while the game went on |
| Info, the default | the folders and discs, what was started, the settings, controllers, the graphics card, each level the game goes to, and Debug until the game turns its picture on |
| Debug | how the console is set up, the files the game opens, the GPU's summary every ten seconds |
| Trace | every call of the kernel and every draw list, 60 lines a second and more |

The toolkit prints without levels. `runtime/log.c` has a table of texts that decides, and a
line nobody knows counts as Info. After a crash everything is kept. Without the launcher
the game prints all of it to the terminal, whatever the level.

"Open the log" is on the settings page and on every error page, which also says
in small writing what exactly went wrong. The translator's own output is in
`gen/<version>/recompile.log`.

## Updates

`runtime/launcher/update.c` asks GitHub at every start, in the background, and only in a
package: `tools/package.py` puts a `version.txt` beside the program. The setting
`updates` holds the channel.

| Channel | Release on GitHub |
|---|---|
| Nightly | the pre-release `nightly`, made anew with every push to `main`. Where a nightly starts |
| Stable | the latest release. Where a tag `v*` without a hyphen starts |
| Off | nothing is asked |

The notes of each release end with a line the CI writes,
`<!-- build sha=abc1234 time=1766248061 version=... -->`. Newer is what was committed
later than this program, so changing the channel never goes back to an older version.
The file is checked against the sha256 that GitHub names. Without `curl`, which every
system has, or without a connection nothing is offered, and the log says why.

| Package | How it is replaced |
|---|---|
| Windows installer | the new one runs silently over the same folder (`/RELAUNCH=1`) and starts the launcher again |
| Linux AppImage | the file changes places with the new one |
| Linux tar.gz | the folder changes places with the new one |
| macOS app | the app out of the DMG changes places with the old one |
| Windows zip, or a place that cannot be written to | the launcher opens the release's page instead |

The new version gets the folders of the old one through `FE_USER_DIR` and
`FE_LAUNCHER_HOME`. If the old one cannot be replaced, it goes back to its place.
Discs are translated again only when that is needed ([above](#preparing-a-disc)).

`tools/update_test.py` goes the whole way with a stand-in for GitHub that
`FE_UPDATE_URL` names. The CI runs it with the packages of every system before
they are published.

## The remaster

"Remaster the textures" makes a texture pack from the chosen disc, four times as large, with
an upscaler on the graphics card. Nothing of it comes with the program; the player downloads
it here:

| What | From | License |
|---|---|---|
| Real-ESRGAN's program `realesrgan-ncnn-vulkan` | its release v0.2.5.0 on GitHub, for Windows, Linux on x86-64 and macOS | MIT |
| UltraSharp by Kim2091 | the author's page on Hugging Face | CC BY-NC-SA 4.0 |
| HDCube 3 by Venomalia | the author's repository on GitHub | CC BY-NC-SA 4.0 |
| Remacri by FoolhardyVEVO | Upscayl's repository on GitHub | CC BY-NC-SA 4.0 |
| Nomos8kSC by Philip Hofmann | Upscayl's repository of further models on GitHub | CC BY 4.0 |

Each address names one fixed version, and each file is checked against a sha256 in
`runtime/launcher/remaster.c`. HDCube 3 exists only for PyTorch: `checkpoint.c` copies its
numbers into the form the program reads, and does not look at the instructions in that file.

| Step | What |
|---|---|
| Test | six pictures of our own go through the card. It has to answer within three minutes, and its pictures made small again must look like what went in, which a driver that computes wrong does not manage. The speed gives the time the work will take |
| Before the upscaler (`upscale.c`) | a texture gets a margin, from its other side when its edges fit each other, else mirrored, so that no seam comes in; colour grows under what is transparent, or its black would come in as a dark edge |
| After it | the margin goes, and the transparency comes back, made larger apart from the colours. Cut out stays cut out |
| Without the upscaler | lightmaps, which have no detail to find, and textures of 16 pixels and less, in which it only invents; both are made larger smoothly |
| Left out | fonts and the legal notices, whose writing it makes unreadable |

The pack is `Texture packs/Remaster <model>`. A texture goes there when it is done, so after
Cancel the next time goes on from there, and at the end the pack is switched on. An upscaler
that ends early is started again for what is left, as long as that brings something.

`tools/remaster_test.py` goes through all of it without showing a window: every model, no net,
a wrong file and going on after Cancel. `FE_UPSCALER_URL` names a stand-in for the net.

## Testing it

`FE_LAUNCHER_SCRIPT` names a file with one step a line:

```
answer D:/discs/usa.iso
key Tab
key Return
until main
shot build/runs/main.bmp
quit
```

| Step | Does |
|---|---|
| `wait 500` | waits that many milliseconds |
| `until main` | waits for a page: `welcome`, `main`, `settings`, `saves`, `pick` (which one), `prepare`, `update`, `error`, or `game` while it runs. `looked`: for GitHub's answer about updates |
| `click X Y` | a click at design pixels |
| `key Tab` | a key, by SDL's name for it |
| `answer FILE` | what the next file dialog answers |
| `shot FILE` | saves the next frame as a BMP |
| `quit` | closes the window |

`tools/launcher_pictures.py` takes pictures of Welcome and Discs with a newer version
on offer, in both languages.
