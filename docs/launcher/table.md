# The table

The launcher is a camp table at night, seen in a stage of 1920x1080 that is scaled to the window. The
table is a scene of our own, rendered once with Blender; the program ships its light, not a finished
picture, and adds it up in every frame. Nothing of it comes from the game.

| File in `assets/launcher/` | What |
|---|---|
| `moon.jpg`, `lamp.jpg`, `fire.jpg` | the table in the light of each group of lamps, linear light to the power of 1/2.2 |
| `normal.jpg`, `colour.jpg` | which way everything faces and its colour, for the light of the pointer |
| `depth.jpg` | how near everything is, for the small shift when the pointer moves |
| `things.png` | the number of the thing at each place, times 20: what the pointer is on, and the edge that lights up |
| `way.png` | the way on the map in red, how far along it is in green, the cross in blue |
| `card`, `telegram` | the sheets that come and go, as `.jpg` with what is solid of them as `.png` |
| `stamps.png` | the stamps of the four discs |
| `dive.mjpeg` | 48 pictures of the way down to the cross, 30 a second, one JPEG after the other |
| `sources/` | pictures the papers and the medal are made from; not in the program |

## Drawing

| Step | Where |
|---|---|
| The light is added up, flickers, and is developed, in a pass of our own into a texture. SDL's renderer cannot take our shader: under Direct3D 12 its own are in another format, and the two do not mix | `scene.c`, `light_source` |
| Fireflies, moths and dust, whose places follow from the time | `scene.c`, `draw_life()` |
| Papers and entries. What is written on a paper goes through the perspective of its four corners, the pointer goes the same way back | `ui.c`, `ui_paper()` |
| During the dive the same is written with the corners of the picture that is shown, so it stays on the paper | `table_places.c` |

Vulkan comes first, as for the game; the page Picture can choose DirectX 12 for both. Without a graphics
card, or with a driver that only pretends to be one, `still_light()` puts the same table together on the
processor, once for each change. Then nothing moves, and everything else works. `SDL_RENDER_DRIVER=software`
asks for it. Nothing moves either where Windows is told to show no animations.

The pictures are resources of the program on Windows and taken in with `.incbin` elsewhere (`art.c`): a
launcher without them could not say what is missing.

## Making the pictures

```
python tools/launcher_art.py                  # everything: two minutes with an RTX 4080
python tools/launcher_art.py ids sheets       # only parts of it
```

| Tool | Does |
|---|---|
| `tools/launcher_papers.py` | draws map, notebook, passport, stamps, photos, telegram and postcard |
| `tools/launcher_table.py` | builds the scene inside Blender and renders it |
| `tools/launcher_art.py` | runs both, and turns the results into `assets/launcher/` and `table_places.c` |

Needs Blender 5, Pillow and numpy. The strengths of the lamps are in three places that belong together:
`light_source` and `still_light()` in `scene.c`, and `SHARES` in `launcher_table.py`, which the dive has to
begin with.
