# Testing the launcher

`FE_LAUNCHER_SCRIPT` names a file with one step a line:

```
answer D:/discs/usa.iso
choose CHOOSE
until main
choose SOUND
shot build/runs/sound.bmp
quit
```

| Step | Does |
|---|---|
| `wait 500` | waits that many milliseconds |
| `until main` | waits for a page: `welcome`, `main`, `tools`, `textures`, `remaster`, `packs`, `pack`, `delete`, `files`, `settings`, `saves`, `pick` (which one), `prepare`, `update`, `error`, or `game` while it runs. `looked` waits for GitHub's answer about updates, `rested` until the remaster has nothing left to do |
| `choose PLAY` | chooses an entry by the name of its text in `texts.h` without `T_`, or by the text itself. The script stands still when there is none |
| `click X Y`, `point X Y` | a click, or only the pointer, at design pixels |
| `motion` | lets things take their time. A script begins without flights of the camera, boards that turn over, cards that slide in and the lamp that goes out |
| `key Tab` | a key, by SDL's name for it |
| `controller xbox` | connects a controller made by SDL, or `playstation`, `nintendo`. In a script the real ones are left out |
| `pad a` | pushes one of its buttons, by SDL's name: `b`, `start`, `leftshoulder`, `dpup` |
| `stick 0 1` | tilts its left stick, right and down being 1, until the next `stick` |
| `answer FILE` | is taken in place of the page Files from now on |
| `folder DIR` | the only place on the page Files |
| `shot FILE` | saves the next frame as a BMP |
| `quit` | closes the window |

`FE_LAUNCHER_SHAPE=2.17` gives the window the shape of a phone's screen, with the margins it has there.

Each step is printed with the page and the marked entry before it.

`tools/launcher_pad.py` tries the controller: whether every entry is reached with the directions, what each button
does, choosing a file, and that Start plays. `tools/launcher_pictures.py` takes pictures of every page with a newer version on offer, in both languages,
with `--software` as they are without a graphics card, with `--direct3d12` as they are with that. The log says what
the launcher draws with. `tools/launcher_motion.py` tries what moves: whether the writing goes along with its paper,
the way up to a page and back, the dive with the real game behind it, how many pictures of the flight are seen
(`flight`), and what table and boards cost while nothing happens.
