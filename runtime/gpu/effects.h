#ifndef FE_GPU_EFFECTS_H
#define FE_GPU_EFFECTS_H

/* Effects on the picture of the world before the display goes on top of it:
 * bloom, sharpening and stronger colours, each a pass over the whole surface on
 * the card. */

#include "surfaces.h"

/* Each from 0, off, to 2. */
void effects_set(int sharpen, int bloom, int colors);
int effects_on(void);
/* Runs them over `world`. The passes leave nothing bound. */
void effects_apply(Surface *world);

#endif
