#ifndef FE_GPU_WIDE_H
#define FE_GPU_WIDE_H

/* On a wide screen the game draws the world wider by itself (widescreen.c). What
 * lies on top is made for 4:3 and gets its shape back here: the display goes to
 * the edges, everything else stays in the middle. */

#include "nv2a_backend.h"
#include "textures.h"

typedef struct {
    float scale, offset;        /* of x, from -1 to 1 across the screen */
} WideChange;

/* Whether a vertex program takes positions on the screen. */
int wide_is_flat(const uint32_t (*program)[4], uint32_t start);
/* Whether a batch is drawn with the camera of the display (health and so on). */
int wide_is_display(const Nv2aRawBatch *batch);

/* The width of 4:3 content over the screen's, 1 for no change at all. */
void wide_set_squeeze(float squeeze);
float wide_squeeze(void);
/* `picture` is the texture of a flat batch, NULL when it has none or one the game
 * drew itself. */
WideChange wide_change(const Nv2aRawBatch *batch, int flat, const Texture *picture);

#endif
