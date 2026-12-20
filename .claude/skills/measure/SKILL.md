---
name: measure
description: Measures how evenly the frames come, which frames stutter, and what shaders cost on a first start, with nothing else running. Use when the owner asks whether the game stutters or wants a time measured, in English or German, such as "ruckelt es noch", "Ruckler", "miss mal", "frame pacing", "stutters", "erster Start", "Shader Cache".
---

# Measuring

## Nothing else runs

- No build, no other test, no second game of ours.
- Not the owner's own game: a start in the last minutes is in their log,
  `%LOCALAPPDATA%\The Found Expedition\the-found-expedition.log` on Windows. When unsure,
  ask whether they are playing, and wait.
- One measurement at a time, and each one twice when the numbers matter.

## Commands

```
python tools/slow_frames.py --window --limit 18 --seconds 60
python tools/slow_frames.py --window --limit 18 --seconds 60 --arg=--gpu --arg=direct3d12
python tools/first_start.py
python tools/first_start.py --gpu direct3d12
python tools/levels.py usa && python tools/first_start.py usa --ahead build/runs/levels-usa
```

| Output | Good |
|---|---|
| `slow_frames`: blanks from frame to frame | `1:` for nearly all of them |
| `slow_frames`: frames above 25 ms | none, or one that made a shader |
| `first_start`: frames that made something | tens of milliseconds with Vulkan |
| `first_start --ahead`: made ahead | a fraction of a second |

The tools take the disc played; the numbers so far, in `docs/handoff.md` under "The
stutters" and "The first run", are from the US disc, so name `usa` first to compare with
them. New ones replace them there, with the computer they came from.

## Reporting

Say what ran beside the measurement, if anything did, and which runs do not count because
of it. A run during which the owner played is repeated.
