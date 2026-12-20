#ifndef FOUND_EXPEDITION_CREDIT_H
#define FOUND_EXPEDITION_CREDIT_H

#include <stdint.h>

#include "game_text.h"

/* The project's name and the build line at the foot of the title screen and the
 * main menu. */

/* After the title screen has drawn itself into `context`. */
void credit_draw(const TextAddresses *game, uint32_t title, uint32_t context);

#endif
