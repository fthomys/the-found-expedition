---
name: technical-decisions
description: Non-obvious technical decisions of the pipeline and the runtime that are not visible from one file
metadata:
  type: project
---

- One program for all discs and a library with the translated code of each.
  The generated functions are named after their addresses, so two versions
  cannot be linked together. Updates bring only the program, and players
  do not wait for the compiler again.
- The library uses no C library and no headers of the system: the package
  then needs a compiler but no Windows or Apple SDK, which we may not ship.
  It is clang on every system, so that the code under test is the code
  players get.
- Hooks go in when the translated code is sorted, not in the translator. A
  new hook used to cost a whole translation.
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
  `patches/xboxrecomp/`, applied to a copy in `build/toolkit`. Kernel
  answers that only this game needs are in `runtime/imports.c` instead.
- The renderer uses SDL3's GPU interface, not OpenGL (deprecated on macOS)
  and not Vulkan directly (macOS would need a translation layer, and it is
  far more code for no speed). It draws with Vulkan, Direct3D 12 or Metal;
  Vulkan is the default because Microsoft's shader compiler stutters.
- Vertex programs and register combiners become GLSL and then SPIR-V while
  the game runs. Running vertex programs on the CPU and passing on finished
  triangles, as the toolkit's own back end interface does, would keep the
  slowest part where it was.
- The game's memory does not see what the card draws. Surfaces are found
  again by their address, and a hash of the memory behind them tells
  whether the game itself wrote there.
- The game is never run for a test while a build is going: under that load
  it managed 49 frames in 70 seconds, and the result said nothing.
- The whole preparation on the player's machine is C (`recomp prepare`),
  with SDL3 for files, processes and threads; packages carry no Python
  since 2026-12-21. That includes our own copies of the toolkit's `xiso`
  and `xbe_parser`: the owner first stopped that (no toolkit code in C),
  then chose it after the pros and cons were laid out, for 51 MB less and
  fewer parts that exist only for Python. The Python toolkit stays the
  reference, and every C copy of a toolkit stage has to write the same
  files for all three discs (`tools/compare_stages.py`).

**How to apply:** the current state is in `docs/architecture.md`. Related:
[[project-overview]].
