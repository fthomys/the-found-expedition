#ifndef FOUND_EXPEDITION_UPSCALE_H
#define FOUND_EXPEDITION_UPSCALE_H

#include <stdbool.h>
#include <stdint.h>

#include <SDL3/SDL_surface.h>

/* What a texture needs before and after an upscaler, which knows pictures without
 * transparency and without neighbours: a margin of what lies beside it in the game, colour
 * under what is not to be seen, and the transparency made larger apart from it. */

enum { UPSCALE = 4 };

typedef struct {
    int width, height, margin;
    uint8_t *alpha;             /* with the margin; NULL for a texture without holes. Free it. */
    bool hard;                  /* cut out, no half transparency */
} Upscale;

/* The picture for the upscaler, 24 bits. The pixels are 0xAARRGGBB with the rows from the top. */
SDL_Surface *upscale_before(const uint32_t *pixels, int width, int height, Upscale *plan);
/* The texture from what the upscaler made of it. */
SDL_Surface *upscale_after(SDL_Surface *large, const Upscale *plan);
/* In place of the upscaler, smooth and without new detail. */
SDL_Surface *upscale_soft(const SDL_Surface *picture);

#endif
