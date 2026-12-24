# Architecture

The Found Expedition turns the x86 code of the Xbox game into C on the
player's machine and compiles it into a library, which a native program loads.

```
orig/*.iso -> tools/recompile.py -> gen/<version>/src/*.c -> recomp compile -> gen/<version>/game.dll
                (recomp/)                                     (clang)            |
runtime/, toolkit's src/, SDL3 ------> CMake --------------> the-found-expedition <+
```

| Page | What |
|---|---|
| [translating.md](translating.md) | `recomp`: from the disc image to C, stage by stage |
| [game-library.md](game-library.md) | one program and a library per disc, and when players translate again |
| [runtime.md](runtime.md) | the files of `runtime/`, the hardware, the hooks, the fixes |
| [renderer.md](renderer.md) | drawing on the graphics card, shaders ahead of the game, effects |
| [texture-packs.md](texture-packs.md) | how textures get their names and are replaced |
| [saved-games.md](saved-games.md) | a file per place, our format, importing |
| [launcher](../launcher/README.md) | the window that comes first |

## Repository

| Folder | What |
|---|---|
| `config/` | one file per disc: sha256 of its `default.xbe`, where known that of a changed copy (`also_sha256`), entry point, and addresses the analysis needs to be told (`*.seeds.json`) |
| `recomp/` | our own translator in C, which takes over from the toolkit's stage by stage ([translating.md](translating.md)) |
| `runtime/` | the program around the game ([runtime.md](runtime.md)) |
| `runtime/launcher/` | the window that comes first ([launcher](../launcher/README.md)) |
| `runtime/gpu/` | the renderer ([renderer.md](renderer.md)) |
| `runtime/library/` | what a game library has instead of a C library |
| `patches/` | fixes to the toolkit, applied to a copy of it in `build/toolkit` (`tools/toolkit.py`), and one to SDL for Android |
| `android/` | the Java side of the [app for Android](../android.md) and its manifest |
| `tools/` | translating, building, running, checking ([testing.md](../development/testing.md)) |
| `packaging/` | what the installer, the Linux packages and the Mac app are made with |
| `xboxrecomp/` | the toolkit, an unmodified submodule: translator, Xbox kernel, GPU, sound, USB |
| `assets/` | the icons (`tools/icons.py`) and the launcher's table ([table.md](../launcher/table.md)) |
| `third_party/` | the launcher's fonts, and what reads fonts and pictures for it |
| `docs/` | this documentation |
| `orig/`, `gen/`, `build/` | the discs, the translated code, the programs; ignored by git |
