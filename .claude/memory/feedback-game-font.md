---
name: feedback-game-font
description: Text we add to the game's own screens is drawn by the game in its font, never as an overlay in a font of ours
metadata:
  type: feedback
---

Text that we add to the game's screens (credit line, build info, menu entries)
is drawn by the game in its own font, the way `runtime/menu.c` adds menu
entries. An overlay in Liberation Sans through stb_truetype was tried on
2026-12-20 and rejected by the owner: it looked out of place.

**Why:** additions should look like part of the game.
**How to apply:** for text in the game, go through the game's own text path
(its menu records or its text drawing function). Text outside the game, such as
the launcher, is a separate decision.
