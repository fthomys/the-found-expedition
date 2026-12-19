---
name: technical-decisions
description: Non-obvious technical decisions of the pipeline and the runtime that are not visible from one file
metadata:
  type: project
---

- One program per disc. The generated functions are named after their
  addresses, so two versions cannot be linked together; the launcher will
  pick the program.
- The disassembler runs over every code section, not with `--text-only`
  as the toolkit's guide says. D3D, XGRPH, DSOUND, XMV and XPP are
  sections of their own in this game, and `--text-only` drops them.
- The game links Microsoft's Direct3D, DirectSound and XAPI into itself.
  They are translated like the rest, so the runtime answers at register
  level (pushbuffer, APU, USB), and the toolkit's own D3D8 and DirectSound
  replacements are not in the path.
- The same holds for video: the XMV decoder is part of the game, so no
  system needs a host video codec.
- The runtime checks the sha256 of `default.xbe` at start. Code and data of
  two different discs together would fail much later and unclearly.
- `xboxrecomp/` stays an unmodified submodule, so updates remain a
  checkout of a newer tag. Fixes to it are patches in
  `patches/xboxrecomp/`, applied to a copy in the build folder. Kernel
  answers that only this game needs are in `runtime/imports.c` instead.
- The game is never run for a test while a build is going: under that load
  it managed 49 frames in 70 seconds, and the result said nothing.

**How to apply:** the current state is in `docs/architecture.md`. Related:
[[project-overview]].
