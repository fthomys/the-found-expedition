---
name: saved-games
description: What the owner wants from the saved games, decided on 2026-12-20 as the next big step after the launcher
metadata:
  type: project
---

Decided by the owner on 2026-12-20, next after the launcher's settings page:

- The saved games stop being laid out as on the Xbox's hard disk (`UDATA/41560018/<12 digits>/save.dat`). The plan so far is in docs/roadmap.md, section 6: one file per place with date, level and playing time in its name, and backups.
- Saves from an Xbox can be imported.
- Saves from the PlayStation 2 version too. It is possible: they have the same form as the Xbox's, and real ones ran on all three versions on 2026-12-20.

**Why:** they are Xbox saves today, which nobody can find, name or carry along. Players who still have their old saves should be able to go on with them.
**How to apply:** a player's files are only ever read. Copy them first and work on the copy, for the format as for an import, since saves are often in a folder that is synchronised. What is found out about a format goes into docs/game-notes.md.
