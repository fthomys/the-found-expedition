# The boards

Settings, tools, saved games and errors hang in the jungle behind the table, which the text and the code call
the grove. `boards.c` draws them and knows nothing of what they are for; `launcher.c` tells it a page anew in
each frame, from the title down.

| Board | For |
|---|---|
| the one at the top | the name of the page |
| a plank with short bright ones on it | an action and its two keys, or its button. The one that waits for a new key says so |
| a plank with a value between arrows | a setting. A dot for each choice shows which one it is |
| a plank with a tool that hangs beside it | an entry |
| a short bright plank | what the page is for, such as starting the remaster |
| planks side by side | what there is to read |
| four photos on a line | the places of the saved games |
| the small one at the end | what the setting or the page is about |
| arrow signs on the post | the pages next to this one, a red cross on the one that is open; the one that points the other way leads back |

## Ropes

| Where | How the rope runs |
|---|---|
| from out of the picture to the first plank | in front of it, through a knot (`BOARD_KNOT`) and with its end in a hole (`BOARD_END`). They swing with the board but do not turn over with it |
| to the board with the name | the same without the knot, for which there is no room |
| from one board to the next | behind both, from middle to middle, and nails hold it. So a board that turns, leans or comes nearer never leaves its rope |
| below the photos | from their line, behind what hangs there |

The strands of `rope`, `knot` and `end` belong together: all three are drawn at `ROPE_SCALE`.

## What moves

| When | What happens |
|---|---|
| a page is opened | 0.1 s in which the table comes to rest, half a second in which the camera rises (`rise.mjpeg`), and from two thirds of it on the boards come down and swing out |
| a value changes | its plank turns over, forwards or back, and has the new value on its other side |
| another page of the post | all planks turn over, one after the other. One that is too many folds up, one that was missing folds down |
| the pointer is on a board | it comes nearer and leans towards the pointer, its tool swings |
| back | the boards are pulled up, and the camera sinks to the table |

The papers on the table keep their writing on the way (`rise_papers` in `table_places.c`). Every part is a spring
with a goal, so nothing has to be over before something else begins, and entries can be chosen while their board
still swings. In a test script, without a graphics card and where Windows is told to show no animations there is
no way between: the page is there at once.

## Light

A board has two pictures, one in the light of the moon and one in that of the lantern. The first is the same
everywhere; the second is brighter near the lantern at the lower edge and around the pointer, and flickers. Both
are on one sheet (`SHEET_BOARDS`): the lower half of it has no alpha and so only adds light, and a whole board is
drawn in one go. The sheet has two pixels for each of the stage; up to a window of 2400 pixels it is drawn from a
copy of half the size, because it would look scratched if it were scaled down so far.

How the pictures are made is in [table.md](table.md#making-the-pictures). A new tool needs a place in `BOARDS` and
its model in `make_props()` of `tools/launcher_table.py`.
