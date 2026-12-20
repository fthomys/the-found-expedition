---
name: launcher-decisions
description: What the owner decided about the launcher and the CI on 2026-12-19, and what a first start costs
metadata:
  type: project
---

Decided by the owner on 2026-12-19, next big step after the main menu and the quick start:

- The launcher window comes first at every start, not only at the first one.
- It looks like Harry's notebook: paper, handwriting, sketches, drawn by us so that nothing of the game is in the download. Once a disc has been read it may take the real pictures from there.
- The first version already has: several discs side by side with a choice (which is the choice of language too), monitor, resolution and window or full screen recognised and suggested, saved games (open the folder, back up, restore), and updates.
- CI: every system with every push that touches code, a tag `v*` makes a release, every push replaces a pre-release `nightly` with the packages. Packages start with the launcher.

Measured on the 16-thread PC, one version from the disc image to the finished program: 266 s to unpack and translate (158 s of it the disassembly, 96 s writing the C code, both on one core), 191 s to compile with 14 jobs. A slower machine waits much longer.

Decided on 2026-12-20, packages and CI: the CI is taken from ReSettlered4 and runs on every push and once a day. Windows gets an Inno Setup installer and a zip, macOS an .app in a DMG and a zip, Linux an AppImage and a tar.gz. Updates come later from our own updater; a check against the GitHub releases may go in already, it simply finds none while there are no releases. The launcher links the Discord server directly, the same as ReSettlered4: https://discord.gg/wuhdSvaYra

**Why:** players install nothing and wait once, so the first start decides how the project feels.
**How to apply:** before the window, split the program: our code and the libraries ready in the package, the translated code compiled on the player's machine into a library (docs/roadmap.md, section 5). Then look at the two single-core steps. Repository and releases are public since 2026-12-20, so Actions minutes cost nothing.
