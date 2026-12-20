---
name: project-overview
description: What The Found Expedition is, and the owner's standing decisions with their reasons
metadata:
  type: project
---

A static recompilation of *Pitfall: The Lost Expedition* from its original
Xbox release, built on the xboxrecomp toolkit. The state is in the repo:
`README.md`, `docs/roadmap.md`, `docs/coverage.md`, `docs/game-notes.md`.

The owner's standing decisions:

- The Xbox version is the base because its x86 code and XDK libraries are
  what the toolkit translates. There is no PC version to build on.
- The German, European and US discs all have to run, so players use the
  disc and the language they have. No version is the main one.
- First the whole game as it was. Keyboard and mouse, higher render
  resolutions, an unlocked frame rate (120 and more) and other
  improvements come after that, switchable.
- Windows first, Linux built early, macOS last.
- A launcher comes late: it takes the player's disc, translates it there
  and lets them choose the version, which decides the language: the game never
  asks the console for one.
- "Pitfall" appears only in the subtitle, since the name is a trademark.
- The repository is public since 2026-12-20 and called
  `the-found-expedition-xboxrecomp`. Only the repository: the app, its program
  and its packages stay "The Found Expedition".

**How to apply:** product questions (names, defaults, what becomes a
setting) are the owner's: ask with a recommendation. Technical choices:
[[technical-decisions]].
