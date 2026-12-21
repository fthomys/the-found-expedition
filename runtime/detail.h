#ifndef FOUND_EXPEDITION_DETAIL_H
#define FOUND_EXPEDITION_DETAIL_H

#include <stdint.h>

/* The game swaps in simpler models by distance times a camera's level-of-detail scale
 * (docs/game-notes.md#camera-and-shape-of-the-screen). A smaller scale keeps the detail further away. */

/* After the game worked out a camera's scale. */
void detail_after_lod_scale(uint32_t camera);

#endif
