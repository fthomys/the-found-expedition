#ifndef FOUND_EXPEDITION_CHEATS_H
#define FOUND_EXPEDITION_CHEATS_H

#include <stdint.h>

/* The game's own cheats as switches (docs/game-notes/tuning.md). A switch at 0 leaves its cheat
 * to the game, so the button codes on the title screen still work. */

typedef struct {
    uint32_t flags;             /* the 13 bytes, one a cheat */
} CheatAddresses;

/* Once a frame on the game's thread. */
void cheats_frame(const CheatAddresses *game);

#endif
