#ifndef FOUND_EXPEDITION_NOTICE_H
#define FOUND_EXPEDITION_NOTICE_H

#include <stdint.h>

#include "game_text.h"

/* A line at the top of the game's screen for two seconds, such as what a key switched. */

/* In UTF-8. Any thread; the newest takes the place of the one before. */
void notice_show(const char *text);
/* Before the graphics object ends the frame it drew into `context`. */
void notice_draw(const TextAddresses *game, uint32_t context);

#endif
