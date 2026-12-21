#ifndef FOUND_EXPEDITION_FIXES_H
#define FOUND_EXPEDITION_FIXES_H

/* Fixes to how the game plays. Each has a setting, and without it the game's own code
 * runs alone. They are hooks on functions of the game (docs/game-notes/harry.md). */

/* quick-turn: Harry turns round at once. Before the functions that walk and turn him. */
void fix_quick_turn(void);

#endif
