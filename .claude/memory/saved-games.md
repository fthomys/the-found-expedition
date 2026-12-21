---
name: saved-games
description: What the owner decided about the saved games on 2026-12-20; files per place, shared by all discs, import from Xbox and PlayStation 2
metadata:
  type: project
---

Decided by the owner on 2026-12-20, and built the same day (docs/architecture/saved-games.md):

- The saved games are no longer laid out as on the Xbox's hard disk: one file per place with level, percent, playing time and date in its name.
- The save page in the game keeps its four places. What is saved over goes to the backups, and the launcher brings it back. More places in the game would be a later wish, not now.
- All versions of the disc share the same places.
- Saves from an Xbox and from the PlayStation 2 version are imported by choosing the file, then the place. The launcher does not search other programs' folders.

**Why:** they are Xbox saves today, which nobody can find, name or carry along. Players who still have their old saves should be able to go on with them.
**How to apply:** a player's files are only ever read. Copy them first and work on the copy, for the format as for an import, since saves are often in a folder that is synchronised. What is found out about a format goes into docs/game-notes/saved-games.md.
