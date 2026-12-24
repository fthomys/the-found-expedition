# Game notes

What is known about *Pitfall: The Lost Expedition* for the Xbox and needed again: its
files, its code and its data. Everything here was read from the discs; a guess is marked
as one.

| Page | What |
|---|---|
| [discs.md](discs.md) | the four discs, how they differ, language, TV standard, paths |
| [program.md](program.md) | what the program is made of, its sections, start-up, threads |
| [addresses.md](addresses.md) | every known function and variable, for all four versions |
| [objects.md](objects.md) | the fields of the game's objects in memory |
| [graphics.md](graphics.md) | Direct3D, a frame, text, camera, films |
| [frame-time.md](frame-time.md) | how the game measures time |
| [harry.md](harry.md) | his states, how he turns, his things, the torch |
| [controls.md](controls.md) | the actions and their buttons, what the sticks do, the follow camera, the keys of the PC version |
| [explorers.md](explorers.md) | the people in the cages: their states, and how they leave |
| [tuning.md](tuning.md) | the developers' values, and the cheats |
| [scripts.md](scripts.md) | the functions the levels' scripts call |
| [menus.md](menus.md) | `quickdat.arc`: the menus and other records |
| [archives.md](archives.md) | `index.ind`, the `.arc` files, datasets, films |
| [textures.md](textures.md) | the format of the textures, the pictures of the buttons |
| [sound.md](sound.md) | sound files, the console's setting, the mix bins |
| [saved-games.md](saved-games.md) | `save.dat`, a place in it, the PlayStation 2's files |
| [other-versions.md](other-versions.md) | the PC version compared |

## Rules

- A finding goes in once, on the page it belongs to, and is corrected there when it turns
  out wrong. Not here: what our code does, test runs and dates.
- The pages name a place by its German address. The one for Europe and USA is in
  [addresses.md](addresses.md), which a new address goes into with both.
- Fields of an object go into [objects.md](objects.md), the layout of a file onto the page
  of that file.
- `tools/find_same.py` finds a function of one version in the others, `tools/show_code.py`
  shows its code and who uses it.
