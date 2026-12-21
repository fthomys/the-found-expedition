#ifndef FOUND_EXPEDITION_CHEATS_H
#define FOUND_EXPEDITION_CHEATS_H

#include <stdint.h>

/* The game's own cheats, which a row of buttons on the title screen turns on, as
 * switches (docs/game-notes.md#cheats). A switch at 0 leaves its cheat to the game,
 * so the codes still work. */

typedef struct {
    uint32_t flags;             /* the 13 bytes, one a cheat */
} CheatAddresses;

/* Once a frame on the game's thread. */
void cheats_frame(const CheatAddresses *game);

#endif
