#ifndef FOUND_EXPEDITION_TWEAKS_H
#define FOUND_EXPEDITION_TWEAKS_H

/* The developers' values for how Harry moves and the camera follows him, which the game registers by
 * name at its start (docs/game-notes.md#tuning-values). The player's settings scale some of them. */

/* Before the game's function that registers one: its address, name and kind are
 * the arguments. */
void tweaks_registered(void);
/* Once a frame on the game's thread: puts the values the settings ask for. */
void tweaks_frame(void);

#endif
