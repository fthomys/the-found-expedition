# The table

The launcher is a camp table at night with a jungle behind it, seen in a stage of 1920x1080 that is scaled to
the window. It is a scene of our own, rendered once with Blender; the program ships its light, not a finished
picture, and adds it up in every frame. Nothing of it comes from the game.

| File in `assets/launcher/` | What |
|---|---|
| `moon.jpg`, `lamp.jpg`, `fire.jpg` | the table in the light of each group of lamps, linear light to the power of 1/2.2 |
| `normal.jpg`, `colour.jpg` | which way everything faces and its colour, for the light of the pointer |
| `depth.jpg` | how near everything is, for the small shift when the pointer moves |
| `things.png` | the number of the thing at each place, times 20: what the pointer is on |
| `outlines.png` | how far it is to the edge of each thing, for a smooth line around the one that is marked at any size of the window. Narrow gaps in the camera are filled (`CLOSED` in `launcher_art.py`), or the lines of both sides would run into each other. Where each one is on it, is in `table_places.c` |
| `way.png` | the way on the map in red, how far along it is in green, the cross in blue |
| `grove-*.jpg` | the jungle behind the table, where the [boards](boards.md) hang: the same six pictures as for the table. The moon's has the blue air between the trunks in it, less compressed than the others, or squares show in it. In its depth the near things reach over their edges and all of it is soft, or trunks would tear when the pointer moves |
| `grove-water.png` | where the stream is, which the shader lets flow |
| `card`, `telegram` | the sheets that come and go, as `.jpg` with what is solid of them as `.png` |
| `boards-moon.jpg`, `boards-lamp.jpg`, `boards.png` | planks, signs, ropes, tools and photos in both lights, and what is solid of them. Where each one is, is in `table_places.c` |
| `stamps.png` | the stamps of the four discs |
| `dive.mjpeg` | 192 pictures of the way down to the cross, 120 a second, one JPEG after the other |
| `rise.mjpeg` | 60 pictures of the way up from the table to the jungle, in half a second, 1600x900 |
| `sources/` | pictures the papers and the medal are made from; not in the program |

## Drawing

| Step | Where |
|---|---|
| The light is added up, flickers, and is developed, in a pass of our own into a texture. SDL's renderer cannot take our shader: under Direct3D 12 its own are in another format, and the two do not mix | `scene.c`, `light_source` |
| Beside the stage, on a phone's longer screen, the picture goes on mirrored, out of focus and into the dark | `scene.c`, `scene_margins()` |
| Fireflies, moths and dust, whose places follow from the time | `scene.c`, `draw_life()` |
| The jungle goes through the same shader with its own pictures, air that drifts between the trunks instead of the steam, and a stream: waves run towards the player on the plane of its floor, shift the picture and glint. The camera's place for that is in the shader as in `launcher_table.py`. They are read while the table is already there, so that it is seen as early as without them | `scene.c`, `take_grove()` |
| The way on the map grows as far as something is; where its end is at each step stands in `way_places` | `ui.c`, `ui_way_sign()` |
| Papers and entries. What is written on a paper goes through the perspective of its four corners, the pointer goes the same way back | `ui.c`, `ui_paper()` |
| Threads of their own unpack the next eight pictures of a flight before they are needed, because one takes longer than a fast screen shows it. The way up, or down again, is read while the table, or a page, is at rest. Of what is not ready in time the last one stays | `scene.c`, `scene_film_ahead()` |
| The game loads during the way down and waits (`--wait`). When it is over and dark, the launcher tells it to open its window and to begin, and hides its own once that is there. On a slow computer it stays dark until then, 20 s at most | `launcher.c`, `let_game_begin()`; `window.c`, `window_run()` |
| During both flights the same is written with the corners of the picture that is shown, so it stays on the paper | `table_places.c` |

Vulkan comes first, as for the game; the page Display can choose DirectX 12 for both. Without a graphics
card, or with a driver that only pretends to be one, `still_light()` puts the same table together on the
processor, once for each change. Then nothing moves, and everything else works. `SDL_RENDER_DRIVER=software`
asks for it. Nothing moves either where Windows is told to show no animations.

The pictures are resources of the program on Windows and taken in with `.incbin` elsewhere (`art.c`): a
launcher without them could not say what is missing.

## Making the pictures

```
python tools/launcher_art.py                  # everything: some minutes with an RTX 4080
python tools/launcher_art.py boards           # only parts of it
python tools/launcher_art.py --convert boards # without rendering it again
```

| Tool | Does |
|---|---|
| `tools/launcher_photos.py` | builds and renders the scenes of the four photos: the crash, the crocodile, the swing over the gorge, the treasure |
| `tools/launcher_papers.py` | draws map, notebook, passport, stamps, photos, telegram, postcard and the burnt leaf |
| `tools/launcher_table.py` | builds the scene inside Blender and renders it |
| `tools/launcher_art.py` | runs them all, and turns the results into `assets/launcher/` and `table_places.c` |

Needs Blender 5, Pillow and numpy. The strengths of the lamps are in three places that belong together:
`light_source` and `still_light()` in `scene.c`, and `SHARES` in `launcher_table.py`, which both flights
have to begin with.
