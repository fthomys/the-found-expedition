# Launcher

Started without `--game`, the program opens its launcher. It takes the
image of the player's disc, has it prepared on their computer, and starts
the game. It comes first at every start.

| In the program | Made on the player's computer |
|---|---|
| the launcher, its pictures and fonts, the runtime | `orig/<version>/`, the unpacked disc |
| nothing of the game | `gen/<version>/`, the translated code and the game library |

The disc image is not needed any more afterwards.

| Page | What |
|---|---|
| [pages.md](pages.md) | the things on the table, and what each page holds |
| [table.md](table.md) | how the table is lit and drawn, and how its pictures are made |
| [boards.md](boards.md) | the pages in the jungle behind it: planks, signs and how they move |
| [preparing.md](preparing.md) | how a disc is prepared |
| [log.md](log.md) | the log and its levels |
| [updates.md](updates.md) | newer versions of the program |
| [remaster.md](remaster.md) | the texture pack made from the player's disc |
| [recomplauncher.md](recomplauncher.md) | setting up and playing from RecompLauncher, without our window |
| [testing.md](testing.md) | driving the launcher from a script |

| File in `runtime/launcher/` | Does |
|---|---|
| `launcher.c` | the pages, and what their entries do |
| `boards.c` | planks, signs, tools and photos: how they look, hang and turn over |
| `scene.c` | the table and the jungle behind it: their light, what moves there, the flights between |
| `ui.c` | the window, the papers and the pen everything is written with |
| `browse.c` | the places and folders of the page Files, read by a thread |
| `pads.c` | the controllers: what their buttons ask for, a direction that is held. Lets go of them while the game runs |
| `art.c` | the pictures of `assets/launcher/`, built into the program |
| `table_places.c` | where everything on the table is, written by `tools/launcher_art.py` |
| `texts.h` | the texts, English and German side by side |
| `update.c` | looks for, fetches and installs a newer version |
| `remaster.c`, `upscale.c`, `checkpoint.c` | the remaster: the way through it, a texture before and after the upscaler, a model from PyTorch |
| `pack_list.c` | the texture packs: counts them, compares them with the disc, deletes them |
| `data_folder.c` | on Android, the [folder](../android.md#data-folder) the player chooses for saved games and settings |
| `system_tools.c` | programs every system has, such as `curl`, and unpacking a zip |

## Where everything is

| System | User folder |
|---|---|
| Windows | `%LOCALAPPDATA%\The Found Expedition` |
| Linux | `~/.local/share/the-found-expedition` |
| macOS | `~/Library/Application Support/The Found Expedition` |

| What | Where in it |
|---|---|
| Saved games and their backups | `Saved games/` |
| Texture packs, each a folder of PNG files named after the game's textures ([texture-packs.md](../architecture/texture-packs.md)) | `Texture packs/` |
| The game's textures as it shows them, written while `write-textures` is on | `Textures of the game/` |
| Settings of launcher and game | `settings.ini` |
| What the graphics card has to prepare, remembered from earlier starts; can be deleted at any time | `shaders.bin` |
| Log | [`the-found-expedition.log`](log.md) |
| The upscaler and its models, downloaded for the [remaster](remaster.md); can be deleted at any time | `Upscaler/` |
| The prepared discs | `orig/` and `gen/`, unless `--home DIR` names another place |

`--user-dir DIR` names another user folder.

## Starting the game

The game is the same program in a process of its own, with `--game`,
`--library` and `--user-dir`. While it starts, the launcher shows the
way down to the cross on the map; then it hides, gives the graphics card's memory back, and comes
back afterwards. A crash cannot take the launcher along, and the page then offers
the log.
