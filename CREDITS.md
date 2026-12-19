# Credits

*Pitfall: The Lost Expedition* was developed by Edge of Reality and
published by Activision. The Found Expedition contains none of it: every
player brings their own disc.

## Code this project builds on

| What | Where | License |
|---|---|---|
| [xboxrecomp](https://github.com/sp00nznet/xboxrecomp) 0.19.0 by sp00nznet and contributors: the x86 to C translator, the Xbox kernel replacement and the graphics, sound and USB models | submodule `xboxrecomp/` | MIT, with the parts below |
| APU and NV2A code from [xemu](https://github.com/xemu-project/xemu) (espes, Jannik Vogel, Matt Borgerson) | `xboxrecomp/src/apu/`, `xboxrecomp/src/nv2a/`, files listed in `xboxrecomp/NOTICE` | LGPL-2.1-or-later |
| [Capstone](https://www.capstone-engine.org/), the disassembler of the translator | Python package, not part of the repository | BSD 3-clause |

SDL2, libepoxy and OpenSSL are linked on Linux and macOS.

## Our own

Everything outside `xboxrecomp/` is licensed GPL-3.0-or-later
([LICENSE](LICENSE)).
