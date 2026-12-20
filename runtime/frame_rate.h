#ifndef FOUND_EXPEDITION_FRAME_RATE_H
#define FOUND_EXPEDITION_FRAME_RATE_H

#include <stdint.h>

#include "game_text.h"

/* The frames a second at the top left of every screen, while the setting
 * show-frame-rate is on: their number, how long they took on average and the
 * longest of the last second. */

/* Before the graphics object ends the frame it drew into `context`. */
void frame_rate_draw(const TextAddresses *game, uint32_t context);

#endif
