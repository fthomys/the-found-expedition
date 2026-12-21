#ifndef FOUND_EXPEDITION_DISCORD_H
#define FOUND_EXPEDITION_DISCORD_H

#include <stdbool.h>

/* The game on the player's Discord profile. It talks only to the Discord app on the same
 * computer, over the pipe that app opens for it, and to nobody while the setting is off. */

/* On a thread of its own, so that Discord cannot hold up the game. Without a window only
 * where FE_DISCORD names a stand-in for the app, see docs/development/testing.md. */
void discord_start(bool headless);

/* The two lines below the name, in UTF-8. An empty one is left out. */
void discord_show(const char *details, const char *state);

#endif
