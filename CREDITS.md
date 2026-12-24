# Credits

*Pitfall: The Lost Expedition* was developed by Edge of Reality and
published by Activision. The Found Expedition contains none of it: every
player brings their own disc.

## Code this project builds on

| What | Where | License |
|---|---|---|
| [xboxrecomp](https://github.com/sp00nznet/xboxrecomp) 0.19.0 by sp00nznet and contributors: the x86 to C translator, the Xbox kernel replacement and the graphics, sound and USB models | submodule `xboxrecomp/` | MIT, with the parts below |
| APU and NV2A code from [xemu](https://github.com/xemu-project/xemu) (espes, Jannik Vogel, Matt Borgerson) | `xboxrecomp/src/apu/`, `xboxrecomp/src/nv2a/`, files listed in `xboxrecomp/NOTICE` | LGPL-2.1-or-later |
| [SDL3](https://www.libsdl.org/) 3.4.22 by Sam Lantinga and contributors: window, input and the graphics card | downloaded by the build | zlib |
| [glslang](https://github.com/KhronosGroup/glslang) 16.7.0 by the Khronos Group and contributors: compiles shaders while the game runs | downloaded by the build | BSD 3-clause and others, see its `LICENSE.txt` |
| [SPIRV-Cross](https://github.com/KhronosGroup/SPIRV-Cross) 1.4.370 by the Khronos Group and contributors: translates shaders for Direct3D 12 and Metal | downloaded by the build | Apache-2.0 |
| [Capstone](https://www.capstone-engine.org/), the disassembler of the translator | 5.0.7, downloaded by the build | BSD 3-clause |
| [stb_truetype](https://github.com/nothings/stb) 1.28 by Sean Barrett and contributors: draws the launcher's writing | `third_party/stb/` | public domain or MIT |
| [stb_image](https://github.com/nothings/stb) 2.34 by Sean Barrett and contributors: reads the launcher's pictures | `third_party/stb/` | public domain or MIT |
| [Patrick Hand](https://fonts.google.com/specimen/Patrick+Hand) by Patrick Wagesreiter: the launcher's handwriting | `third_party/fonts/hand.ttf` | OFL 1.1 |
| [IM Fell English](https://fonts.google.com/specimen/IM+Fell+English) by Igino Marini: the title of the installer and the disk image, and the compass on the launcher's table | `third_party/fonts/title.ttf` | OFL 1.1 |
| [Skranji](https://fonts.google.com/specimen/Skranji) by Font Diner: the launcher's title and headings | `third_party/fonts/heading.ttf` | OFL 1.1 |
| [Special Elite](https://fonts.google.com/specimen/Special+Elite) by Astigmatic: the small print of the stamps, only in the picture | `third_party/fonts/typewriter.ttf` | Apache-2.0 |

OpenSSL (Apache-2.0) is linked on Linux and macOS and built into the packages there.
The Linux AppImage carries the [AppImage runtime](https://github.com/AppImage/type2-runtime)
(MIT); the Windows installer is made with Inno Setup.

The launcher's table is a scene of our own, made with [Blender](https://www.blender.org/), which is not part of
the program.

The packages also carry clang and lld of the [LLVM project](https://llvm.org/) (Apache-2.0 with
LLVM exceptions), as [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) by Martin Storsjö
builds them, on Windows with parts of the [MinGW-w64](https://www.mingw-w64.org/) runtime. They
compile the game on the player's computer. The app for Android has them built from LLVM's own release
(`tools/android_clang.py`), and an SDL3 that starts programs there (`patches/sdl/`). Every license text is in the folder `licenses` of a
package.

## What helped to understand the game

The notes of [Pitfall Expanded Edition](https://github.com/rams95blue/Pitfall-Expanded-Edition) on the PC version told
where to look for the follow camera, the sling, the raft and the ice picks. None of its code is used.

## What the launcher downloads for the remaster

Nothing of this is in the program. Players who use "Remaster the textures" get it from these
places:

| What | License |
|---|---|
| [Real-ESRGAN-ncnn-vulkan](https://github.com/xinntao/Real-ESRGAN-ncnn-vulkan) by Xintao Wang and contributors, with [ncnn](https://github.com/Tencent/ncnn) by Tencent: runs the models | MIT, ncnn BSD 3-clause |
| [UltraSharp](https://huggingface.co/Kim2091/UltraSharp) by Kim2091 | CC BY-NC-SA 4.0 |
| [HDCube 3](https://github.com/Venomalia/HDcube) by Venomalia, made for GameCube and Wii textures | CC BY-NC-SA 4.0 |
| [Remacri](https://openmodeldb.info/models/4x-Remacri) by FoolhardyVEVO, in the form [Upscayl](https://github.com/upscayl/upscayl) made of it | CC BY-NC-SA 4.0 |
| [Nomos8kSC](https://openmodeldb.info/models/4x-Nomos8kSC) by Philip Hofmann, in the form [Upscayl](https://github.com/upscayl/custom-models) offers | CC BY 4.0 |

## Our own

Everything outside `xboxrecomp/` and `third_party/` is licensed GPL-3.0-or-later
([LICENSE](LICENSE)).
