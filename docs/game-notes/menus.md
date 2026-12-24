# Menus and quickdat.arc

Each entry of `quickdat.arc` is a set of named records, loaded to an address of its own (`ui` to
0x00500000), so its pointers are ready to use. `tools/quick_data.py` shows them.

| Offset | Content |
|---|---|
| 0x2C | the address the part from 0x30 on is loaded to |
| 0x30 | pointer to the source file's name, number of types |
| 0x38 | a row of five words per type: name, records, names of the records (0: they belong to others), number, size |

A text is a pointer to a pointer to UTF-16.

## Levels

The set `levels` has a `LevelDescription` (208 bytes) per level: +0x04 the hash
of its name, +0x44 its title as the player reads it, in the disc's language.
Texts are in a second part of the file, at the offset in +0x1C, which is loaded
behind the first one, whose size is at +0x08, at the next multiple of 8.

21 of the 90 are test levels of the developers, titled `0-` and a first name, whose own names
are not spelled out on the disc. Nothing in the game leads there. `0-jason` (050BF177) does
not load: right after the call the game goes to address 0.

## Pages and items

The menus are in `ui`. A page is a `UIDDMenuDef` (72 bytes): frame colours and
sizes first, +0x38 its picture (`UIMenuPageDataset`), +0x3C its items. An item is
three words: kind, name of its record, and 0, or 1 and 2 for variants of which one
is shown. Lists have their length in front.

| Kind | Record | Fields known |
|---|---|---|
| 2, text | `UIDDTextIconDef`, 76 bytes | +0x00 and +0x08 x and y from 0 to 1, +0x0C its command, +0x10 hash of the font, +0x14 kind of what it opens (1: a page, 7: a question) and +0x18 its name, +0x20 the text, +0x2C size |
| 3, slider | `UIDDSliderIconDef`, 76 bytes | x and y at +0x24 and +0x2C, font +0x40, text +0x44, size +0x48; the slider itself to the right of that by +0x00, its start value +0x18, its step +0x1C |
| 4, choice | `UIDDAdjustableIconDef`, 104 bytes | as the slider; +0x18 the list of texts to choose from, +0x1C the one "Default Values" sets |

`PauseOptionsControlsRemapXBox` gives the buttons their actions and shows a controller; the disc has the same page for
the PlayStation 2 and the GameCube.

`PauseTest` is a page without items on
blank paper that nothing opens. The main menu is `FrontEndMain`, the one in a
running game `PauseMain`.

## Questions and commands

A question is a `UIDDDialogMenuDef` (20 bytes): +0x00 x, +0x04 y, +0x08 width,
+0x0C its answers, +0x10 its text. An answer is its text and its command.
`QuitGame` is one. Commands are numbers, and one that the game does not know does
nothing:

| Command | What |
|---|---|
| 100 | no, close the question |
| 101, 115 | open the page, ask the question named in the record |
| 109 | leave the running game |
| 122 | "Default Values" |
| 126, 152 | new game, credits |
| 153, 154 | `main.emu_1` and `main.emu_2`, Pitfall and Pitfall II |

## Values

The options are `PauseOptions`, which the main menu and the pause menu both open,
`PauseOptionsControls`, `PauseOptionsVideo` and, with a type of its own,
`PauseOptionsAudio`. A slider's or a choice's value is in
a list of the game under the name of its record, with the kind as a digit before it
and `SliderValue` or `AdjustableValue` behind it, such as
`4video.hidehudAdjustableValue`. The same list holds progress (`a01ELevelVisited`).

The functions that read and write the list, and the ones that find a record or make a page, are in
[addresses.md](addresses.md#menus).
