# Scripts

The levels run on scripts (3,584 of them in `scripts.arc`). 953 functions
of the program are open to them, the same ones on every disc, in tables of
four words a row:

| Word | Content |
|---|---|
| 0 | name |
| 1 | parameters, one letter each, or `0` for none: `i` whole number, `f` float, `v` vector, `m` matrix, `s` text, `r` any resource, `p` an instance in the level, and one letter per kind of resource (`a` animation, `e` script, `h` shader, `o` sound, `t` particle type, `w` model) |
| 2 | kind of result in the same letters, or a space |
| 3 | address |

`tools/script_functions.py` lists them. A function gets the
[context](objects.md#scripts-and-levels) of its script with a stack of cells. A resource in
a cell is the hash of its name. 0x002DE3D0 takes the top cell off, and the cell below the
arguments receives the result.

| Function | What |
|---|---|
| `LoadLevel(r)` | asks the level manager for a level; ignored in the menus, before a game runs |
| `StartLevel(r)` | calls the level manager's start itself instead of asking for it |
| `GetCurLevel()` | the hash of the running level's name, 0 in the menus |
| `StartSaveUi()` | opens the page for saving |

Those for Harry's things are in [harry.md](harry.md#his-things).
