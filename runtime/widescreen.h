#ifndef FOUND_EXPEDITION_WIDESCREEN_H
#define FOUND_EXPEDITION_WIDESCREEN_H

/* The game draws the world as wide as it is told. Its cameras ask one function
 * for the width of the screen over its height; here it answers what the window
 * shows, and cameras that are already set up follow when that changes. */

#include <stdint.h>

/* What texts, the display and the notebook are made for: the pixels of a TV are
 * not square. */
#define WIDESCREEN_FLAT 1.31f

/* Width over height, 0 for what the game would say itself. On any thread. */
void widescreen_set(float aspect);

/* In place of the game's function that returns the aspect ratio. */
void widescreen_answer(void);
/* On entry of the two methods that set a camera's projection, the plain one and
 * the one at `projection`, and of the one that draws with the latter's camera. */
void widescreen_projection_set(void);
void widescreen_camera_used(uint32_t projection);

#endif
