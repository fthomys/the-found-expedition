#ifndef FOUND_EXPEDITION_FRAME_RATE_H
#define FOUND_EXPEDITION_FRAME_RATE_H

#include <stdint.h>

#include "game_text.h"

/* The lines at the top left while show-frame-rate is on: the frames a second, and the mean and
 * the longest frame time of the last second. */

/* Before the graphics object ends the frame it drew into `context`. */
void frame_rate_draw(const TextAddresses *game, uint32_t context);

#endif
