---
name: render-bug
description: Finds why the game draws something wrong, such as light, darkness, missing or broken pictures, by recording a frame with and without the effect, comparing their draws and taking vertex programs and texture stages apart. Use for a report of a graphics fault, in English or German, such as "die Fackel leuchtet nicht", "zu dunkel", "Grafikfehler", "da ist so eine Box", "the light is broken", "something is missing on screen".
---

# A graphics fault

## 1. Ask first

| Question | Why |
|---|---|
| Which level? | The player's Discord profile shows it; logs of builds after 2026-12-20 have `[LEVEL]` lines |
| Vulkan or DirectX 12? | The log says "drawing with" |
| Does F10 change it? | If not, the plain renderer is at fault and not one of the improvements |
| A picture | Hard edges, a wrong colour or a missing shape each point somewhere else |

A log a player sends stays theirs: read it, keep it in `orig/` or the scratch folder, never
in git, and never name the player in the repository. Look for `not supported`, `[CRASH]`
and the `[BOOT] settings:` line.

## 2. Catch the frame

Take the owner there with the skill `visit`, with `--record`. At the place:

```
python tools/call.py germany --keep on
python tools/call.py germany HarryQueueInventoryItem:emptyhands     # or whatever turns it off
python tools/call.py germany --keep off
python tools/frame_diff.py build/runs/visit/keep-off.txt build/runs/visit/keep-on.txt
```

What only the frame with the effect has is the effect. The pictures beside the lists
show what the owner saw.

## 3. Take it apart

```
python tools/vertex_program.py build/runs/visit-user/shaders.bin PROGRAM
python tools/frame_diff.py OFF ON --program PROGRAM
```

The vertex program shows what each texture stage gets (`oT0` to `oT3`). A draw's
`stages` line holds five bits a stage: 1 projects 2D, 2 projects 3D, 3 a cube map, 4
passes the coordinates on, 5 clips. Its `texture` lines give the whole format word:

| Bits | What |
|---|---|
| 2 | a cube map |
| 4 to 7 | dimensions: 2 flat, 3 a 3D texture |
| 8 to 15 | colour format, as `runtime/gpu/textures.c` names them |
| 16 to 19 | mipmap levels |
| 20 to 23, 24 to 27, 28 to 31 | width, height and depth as powers of 2 |

Then read what `runtime/gpu/` makes of it: `textures.c`, `pixel_shader.c`,
`vertex_shader.c`, `pipelines.c`.

## 4. Fix and check

- The owner looks at the same place again; compare the `--keep` pictures before and after.
- `python tools/levels.py usa a05 b70 c09 s60 --jobs 4 --play 8` for what else it touches.
- What was learnt about the game goes into `docs/game-notes.md`, the state into
  `docs/handoff.md`. Name what was not seen, such as Direct3D 12 or Metal.

The torch in the dark caves is the example: its light is a 3D texture, which the renderer
read as a flat one ([game-notes.md](../../../docs/game-notes.md#harry)).
