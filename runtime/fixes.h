#ifndef FOUND_EXPEDITION_FIXES_H
#define FOUND_EXPEDITION_FIXES_H

#include <stdint.h>

/* Fixes to how the game plays, as hooks on its functions. One with a setting leaves the
 * game's own code alone while that is 0. */

/* quick-turn: Harry turns round at once. Before the functions that walk and turn him
 * (docs/game-notes/harry.md). */
void fix_quick_turn(void);

/* No setting, the game would hang: an explorer who gave Harry his idol always gets to leave
 * (docs/game-notes/explorers.md). After the function that says whether he goes on in a frame. */
void fix_explorer_leaves(uint32_t explorer);

#endif
