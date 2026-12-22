# Pages

The window shows a camp table at night ([table.md](table.md)) with 1920x1080 design pixels. It opens at two
thirds of the screen's width, can be made larger and smaller, and keeps its shape.

| Thing on the table | Leads to |
|---|---|
| the notebook, or Enter | playing. On its right page are the chosen disc, the newest saved game, and a line that leads to a pack in use that an [older remaster](remaster.md#an-older-pack) made |
| the passport | the discs: a stamp for each one that is ready, a red ring around the chosen one, which is the one played last, else one in the launcher's language. The slip over the next free place adds another |
| the radio, the camera, the compass | the settings, at the page Sound, Picture or Controls |
| the photos | the saved games. The photo of an empty place is black |
| the toolbox | Tools |
| the telegram | a newer version, and there only while one is on offer. All of it installs the version |
| the postcard | the Discord server |
| the lamp, or Escape | goes out, and the launcher closes |
| the line at the bottom | the build, and the way to GitHub |

A thing lights up under the pointer. The red way on the map is the progress while a disc is prepared or a
version is fetched. Pages lie on a card that is pushed in over the table.

| Page | What it holds |
|---|---|
| Welcome | on a small card: what is needed, choosing the disc image, and the language. Shown while no disc is ready |
| New version | on the small card: how much of it has arrived, Cancel |
| Tools | what is not a setting: preparing the chosen disc again, adding a disc, the textures, opening the user folder and the log, the page System of the settings, and in a package looking for a new version; one on offer is beside it and installs it |
| Textures | the [remaster](remaster.md), the texture packs, writing out every texture of the chosen disc with how far it is beside it, opening the folder of the game's textures |
| Remaster the textures | the model, the download, the test, the work and what went wrong, each in place of the one before. OK at the end leads to the table, where Play is |
| Texture packs | every folder in `Texture packs` with its pictures, its size, whether it is on, and in red what is to be done about it. A choice leads to the page of one pack: bringing it up to date, switching it on or off, its folder, and deleting it after a question whose first entry keeps it |
| Saved games | the four places with level, percent, playing time and date; importing one, the backups, the folder |
| Which one | the saved games in a chosen file, or the backups. After that the places are shown to choose from, and what is there goes to the backups |
| Settings | the four pages below, side by side as tabs. The line at the bottom explains the row that is pointed at |
| Picture | from "Original" to "Best" and what is behind it, the texture pack, a window, borderless or full screen, the frame rate from Original to Unlimited, VSync, the frame rate at the top left of the game, the size of the window, Vulkan or DirectX 12 where both work |
| Sound | the sound mode: automatic, stereo, surround 5.1, Pro Logic II or mono |
| Controls | fixes to how Harry is steered, each with a row of its own, such as turning round at once |
| System | the quick start, the game on one's Discord profile, the [updates](updates.md) in a package, the language, the level of the [log](log.md) |
| Preparing | on the small card: the step, the time left, Cancel |
| Error | what went wrong in plain words, the exact reason, and the log |

An entry is chosen with the mouse, or with Tab or the arrow keys and Enter; the keyboard draws a gold
frame around it, or lights the thing up. Escape goes back or quits.

The settings are the ones of the menu in the game and lie in the same
`settings.ini`, so a change in one shows in the other.

The texts are in `runtime/launcher/texts.h`, English and German side by
side. The window starts in the language of the system; a choice is kept as
`launcher-language` in `settings.ini`.
