#ifndef FOUND_EXPEDITION_STARTUP_H
#define FOUND_EXPEDITION_STARTUP_H

#include <stdint.h>

/* A quick start (the setting quick-start): straight to the title screen, without
 * the legal notice, the two logos and the film that runs before the title. */

/* On entry of the function that takes the game from its start to the title. */
void startup_step(void);
/* On entry of the one that runs the title screen. */
void startup_title(void);

/* Whether the title screen object shows the title or the main menu, not a film. */
int startup_title_or_menu(uint32_t title);

#endif
