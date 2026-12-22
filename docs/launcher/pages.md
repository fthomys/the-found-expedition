# Pages

The window is an open notebook of 960x620 design pixels, shown 1.15 times as
large on the display's scale and never larger than the screen has room for. Its
size is fixed. Everything in it is drawn by `runtime/launcher/ui.c`: the paper and
the desk from noise, lines and rings as strokes of a pen, the writing in two
fonts that are built in. Nothing comes from the game.

| Page | What it holds |
|---|---|
| Welcome | what is needed, and choosing the disc image. Shown while no disc is ready |
| Discs | the prepared discs with their language and a cross at the chosen one: the one played last, else one in the launcher's language. Adding another, Play, the tools, the settings, the saved games, Discord. At the bottom of the left page, here and on Welcome, the way to GitHub. A newer version is a note taped in beside the entries under Play, and on Welcome under the title; the whole note installs it. Without one, a line under Play leads to a pack in use that an [older remaster](remaster.md#an-older-pack) made |
| New version | how much of it has arrived, Cancel |
| Tools | what is not a setting: preparing the chosen disc again, adding a disc, the textures, opening the user folder and the log, and in a package looking for a new version; one on offer is a line under it that installs it |
| Textures | the [remaster](remaster.md), the texture packs, writing out every texture of the chosen disc with how far it is under it, opening the folder of the game's textures |
| Remaster the textures | the model, the download, the test, the work and what went wrong, each in place of the one before. OK at the end leads to Discs, where Play is |
| Texture packs | every folder in `Texture packs` with its pictures, its size, whether it is on, and in red what is to be done about it. A choice leads to the page of one pack: bringing it up to date, switching it on or off, its folder, and deleting it after a question whose first entry keeps it |
| Saved games | the four places with level, percent, playing time and date; importing one, the backups, the folder |
| Which one | the saved games in a chosen file, or the backups. After that the places are shown to choose from, and what is there goes to the backups |
| Settings | leads to the four pages below. There the left page explains the row that is pointed at |
| Picture | from "Original" to "Best" and what is behind it, the texture pack, a window, borderless or full screen, the frame rate from Original to Unlimited, VSync, the frame rate at the top left of the game, the size of the window, Vulkan or DirectX 12 where both work |
| Sound | the sound mode: automatic, stereo, surround 5.1, Pro Logic II or mono |
| Controls | fixes to how Harry is steered, each with a row of its own, such as turning round at once |
| System | the quick start, the game on one's Discord profile, the [updates](updates.md) in a package, the language, the level of the [log](log.md) |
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
