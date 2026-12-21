#ifndef FOUND_EXPEDITION_DETAIL_H
#define FOUND_EXPEDITION_DETAIL_H

#include <stdint.h>

/* Detail in the distance. The game swaps models for simpler ones by their distance
 * times a camera's level-of-detail scale (docs/game-notes.md#camera-and-shape-of-the-screen);
 * a smaller scale keeps them detailed further away. */

/* After the game worked out a camera's scale. */
void detail_after_lod_scale(uint32_t camera);

#endif
