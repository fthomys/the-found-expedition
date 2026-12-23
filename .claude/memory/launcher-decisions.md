---
name: launcher-decisions
description: What the owner decided about the launcher, its first early build and the CI (2026-12-19 and 20), and what a first start costs
metadata:
  type: project
---

Decided by the owner on 2026-12-19, next big step after the main menu and the quick start:

- The launcher window comes first at every start, not only at the first one.
- All of it is made by us, so that nothing of the game is in the download. Once a disc has been read it may take the real pictures from there. It looked like Harry's notebook until 2026-12-22, see the end.
- CI: every system with every push that touches code, a tag `v*` makes a release, every push replaces a pre-release `nightly` with the packages. Packages start with the launcher.

Decided on 2026-12-20, the first early build, instead of everything at once as said the day before:

- In it: choosing a disc image, translating with progress, several discs side by side with a choice (which is the choice of language too), playing, window or full screen, opening the folder of the saved games, Discord, and updates through the launcher.
- Right after it: backing up and restoring saved games, recognising and choosing the monitor, resolution.
- Icons, picked up again the same day: the notebook with the red cross for the launcher, a compass for the running game, drawn by us.
- The launcher has a page with the graphics settings, the same values as the menu in the game, and the choice between Vulkan and DirectX 12.
- After the launcher come the saved games: no longer laid out as on the Xbox's hard disk (roadmap, section 6).
- Whatever runs on several cores takes three quarters of them, in the launcher and in our tools, so that the PC stays usable meanwhile.

Measured on the 16-thread PC, one version from the disc image to the finished program: 266 s to unpack and translate (158 s of it the disassembly, 96 s writing the C code, both on one core), 191 s to compile with Visual Studio and 14 jobs. clang 22 with 8 jobs, worked out from 9 % of the files: about 115 s with `-O1`, 160 s with `-O2`, 55 s with `-O0`; it has no trouble with the function MSVC never finishes. A slower machine waits much longer. With the disassembly in C (2026-12-20) a whole first start with the Windows package takes 164 s instead of 341, and with writing the C code in C as well 51 s, 38 s of it the compiler.

Decided on 2026-12-20, packages and CI: the CI follows the one of the sibling project and runs on every push and once a day. Windows gets an Inno Setup installer and a zip, macOS an .app in a DMG and a zip, Linux an AppImage and a tar.gz. The launcher links the Discord server directly, the same as the sibling project: https://discord.gg/8hA4rgVzBG

Added by the owner the same day: the CI has to be as complete as the one of the sibling project, every system for Intel and ARM where it exists, but without Android and for now without Macs with Intel, which hardly anyone has. And the log has to say what is broken: one file for launcher, preparing and game, with "Open the log" on every error page, after the owner met "A part of the program is missing" without a word on which.

Decided on 2026-12-20, how the packages look and Discord:

- The Windows installer and the Mac disk image look like the launcher's notebook, all drawn by us. Installer: the red way on the map grows with the installation, a stamp ("Genehmigt", "Approved") at the end. Disk image: the app is dragged along the way onto the cross, where the Applications folder is, and a note says how to open an unsigned app.
- Discord shows the game as "The Found Expedition": first line the level, second line the percent done, the time, the launcher's notebook as the large picture with "Static recompilation of Pitfall: The Lost Expedition (Xbox, 2004)", and the compass as the small one with the version of the disc and the system. No button to the server: the owner had it taken out again on 2026-12-21. The application's ID is 1584218423049715714, which is public.

Decided on 2026-12-20, updates: the launcher looks for them itself, with channels to choose from in the settings (stable, nightly, off). Without a choice it stays on the channel the package came from. At the bottom of its first page is a link to GitHub.

Decided on 2026-12-22, the overhaul: a launcher that feels like a game, chosen by the owner from three concepts. It is a camp table at night, on which every page is a thing (radio, camera, compass, photos, toolbox, passport with a stamp for each disc, a telegram for a new version), and the lamp quits. Asked for with it:

- Exactly as the concept showed it, without a background sound; there is no sound at all.
- What is written on the papers belongs to them: it moves with the paper when the table shifts, and stays on it during the way down to the cross.
- A pair of compasses lies on the left page of the notebook, on the sketch it drew.
- No plain sheet for settings and tools: the owner liked the planks of the third concept, so these pages are planks on ropes in the jungle behind the table, in the same night. They have every setting of the game's own menu.

**Why:** players install nothing and wait once, so the first start decides how the project feels. The owner wants others to test soon, and whoever has the first build should get the next ones through the launcher.
**How to apply:** before the window, split the program: our code and the libraries ready in the package, the translated code compiled on the player's machine into a library (docs/roadmap.md, section 5). Then look at the two single-core steps. Repository and releases are public since 2026-12-20, so Actions minutes cost nothing.
