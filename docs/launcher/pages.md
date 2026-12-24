# Pages

The window shows a camp table at night ([table.md](table.md)) with 1920x1080 design pixels. It opens at two
thirds of the screen's width and keeps that size.

| Thing on the table | Leads to |
|---|---|
| the notebook, or Enter | playing. On its right page are the chosen disc, the newest saved game, and a line that leads to a pack in use that an [older remaster](remaster.md#an-older-pack) made |
| the passport | the discs: a stamp for each one that is ready, a red ring around the chosen one, which is the one played last, else one in the launcher's language. The dashed frame on the next free place adds another |
| the radio, the camera, the compass | the settings, at the page Sound, Graphics or Controls |
| the pocket knife | the settings from their first page on, Display |
| the photos | the saved games. The photo of an empty place is not developed yet; it develops once something is saved there |
| the toolbox | Tools |
| the telegram | a newer version, and there only while one is on offer. All of it installs the version |
| the postcard, whose postmark is Discord's logo | the Discord server |
| the lamp, or Escape | goes out, and the launcher closes |
| the burnt page from the field diary, with GitHub's mark stamped on it | the repository on GitHub |
| the line at the bottom | nothing: it is the build |

A thing lights up under the pointer. The red way on the map is the progress while a disc is prepared or a
version is fetched, and a small sign goes along at its end with the percentage. What goes on by itself lies on a card that is pushed in over the table. For everything
else the camera rises to the jungle behind the table ([boards.md](boards.md)): the page is a rack of planks on
ropes, the arrow signs on the post beside it lead to the pages next to it, and the one at the foot of the post back.

| On the card | What it holds |
|---|---|
| Welcome | what is needed, choosing the disc image, and the language. Shown while no disc is ready |
| Preparing | the step, the time left, Cancel |
| New version | how much of it has arrived, Cancel |

| Signs on the post | Lead to |
|---|---|
| files | Downloads, Desktop, Documents and the drives, as many as the post has room for: eight. On Linux and macOS the home folder and the whole computer too |
| settings | Display, Graphics, Effects, Sound, Controls, Gameplay, Cheats, System |
| keys and buttons | Moving, Actions, Items, Hands, Mouse, Controller, Controller 2 |
| tools | Tools, Textures, Texture packs, and System of the settings |
| saved games | Saved games, Backups |

| Page in the jungle | What it holds |
|---|---|
| Tools | what is not a setting: preparing the chosen disc again, adding a disc, opening the user folder and the log, and in a package looking for a new version; one on offer is below it and installs it |
| Textures | the [remaster](remaster.md), writing out every texture of the chosen disc with how far it is beside it, opening the folder of the game's textures |
| Remaster the textures | the model, the download, the test, the work and what went wrong, each in place of the one before. OK at the end leads to the table, where Play is |
| Texture packs | every folder in `Texture packs` with its pictures, its size, whether it is on, and in amber when something is to be done about it. A choice leads to the page of one pack: bringing it up to date, switching it on or off, its folder, and deleting it after a question whose first entry keeps it |
| Saved games | the four places as photos on a line, with level, percent, playing time and date; importing one, the folder |
| Backups | what was saved over, to be brought back |
| Files | choosing a disc image or a saved game: what fits first, then the folders; hidden ones and files of other kinds are left out. More than six come in parts, turned with the plank below them or the mouse wheel. Back leads out of a folder, and at the top away. It begins where it was left while the launcher is open. One plank opens the file window of the system, for a file somewhere else. A thread reads the folders (`browse.c`) |
| Which one | the saved games in a chosen file. After a choice here or among the backups the photos ask for the place, and what is there goes to the backups |
| Settings | every setting of the game's own menu and a few that only the launcher has, each on a plank with its value and a dot for each choice. The board at the end explains the one that is pointed at. What they do is in [settings.md](../user/settings.md) |
| Assign keys and buttons | behind the page Controls: every action with its two keys, sorted into Moving, Actions, Items and Hands, the settings of the mouse, and on two pages what each button of a controller does in a level, in the signs of the one that is connected. After a key is chosen the next one pressed takes its place, mouse buttons and the wheel included; Delete leaves it empty, Escape keeps it. A key that had another action loses it; two buttons change places. F1 to F12 and Start cannot be given |
| Error | what went wrong in plain words, the exact reason, and the log |

An entry is chosen with the mouse, the keyboard or a controller. The last two draw a gold frame around it, or light
the thing up, until the mouse moves. The left half of a value takes the one before and the right half the next.

| Controller | Keyboard | Does |
|---|---|---|
| directional pad, left stick | arrow keys | to the entry that lies in that direction; to the left and right on a setting another value |
| | Tab, Shift and Tab | to the next entry and the one before |
| A | Enter, Space | chooses |
| B | Escape | back. On the table only Escape quits, and only Escape cancels a disc that is being prepared or a version that is fetched |
| LB, RB | Page Up, Page Down | to the sign above or below on the post |
| Start | Enter while nothing is marked | plays, from the table |

The buttons are the ones at these places of an Xbox controller. Only on a Switch controller A and B are the ones with
these letters. While a controller is in use, its own signs for
B, LB and RB are on the boards. Every controller that is connected works, and one that is there at the start has Play
marked. Back on the table the thing that led away is marked.

The settings are the ones of the menu in the game and lie in the same
`settings.ini`, so a change in one shows in the other.

The texts are in `runtime/launcher/texts.h`, English and German side by
side. The window starts in the language of the system; a choice is kept as
`launcher-language` in `settings.ini`.
