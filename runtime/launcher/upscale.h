#ifndef FOUND_EXPEDITION_UPSCALE_H
#define FOUND_EXPEDITION_UPSCALE_H

#include <stdbool.h>
#include <stdint.h>

#include <SDL3/SDL_surface.h>

/* Upscalers know neither transparency nor neighbours. A texture first gets a margin of what lies
 * beside it in the game and colour along its holes, and its transparency is enlarged separately. */

enum { UPSCALE = 4 };

typedef struct {
    int width, height, margin;
    uint8_t *alpha;             /* with the margin; NULL for a texture without holes. Free it. */
    bool hard;                  /* cut out, no half transparency */
} Upscale;

/* Whether a texture has pixels that are not seen. */
bool upscale_has_holes(const uint32_t *pixels, int width, int height);
/* The picture for the upscaler, 24 bits. The pixels are 0xAARRGGBB with the rows from the top. */
SDL_Surface *upscale_before(const uint32_t *pixels, int width, int height, Upscale *plan);
/* The texture from what the upscaler made of it. */
SDL_Surface *upscale_after(SDL_Surface *large, const Upscale *plan);
/* In place of the upscaler, smooth and without new detail. */
SDL_Surface *upscale_soft(const SDL_Surface *picture);

#endif
