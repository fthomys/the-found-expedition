#ifndef FE_GPU_SURFACES_H
#define FE_GPU_SURFACES_H

/* Frame buffers, depth buffers and textures the game renders itself. They live on the card, `scale`
 * times larger; the game's memory only sees what was drawn when the game copies it there. */

#include <SDL3/SDL_gpu.h>

#include "textures.h"

typedef struct {
    uint32_t address, pitch, bytes;     /* bytes of one pixel */
    uint32_t width, height;             /* in the game's pixels */
    int depth, swizzled;
    /* The picture has one sample per pixel, or for a depth buffer as many as are
     * drawn. With anti-aliasing, colours are drawn into `samples` instead. */
    SDL_GPUTexture *picture, *samples;
    enum { SAME, SAMPLES_NEWER, PICTURE_NEWER } state;
    int resolves;                       /* the pass that drew last makes the picture when it ends */
    int drawn;                          /* holds more than the game's memory does */

    SDL_GPUTexture *upload;             /* in the game's size */
    uint32_t uploaded;                  /* the commands it was last filled in */
    uint64_t hash;                      /* of the game's memory behind it */
    uint32_t checked, used;             /* frames */
} Surface;

void surfaces_start(SDL_GPUDevice *device);
/* Between two frames: colours stay, depth starts anew. */
void surfaces_change(uint32_t scale, uint32_t samples);
uint32_t surfaces_scale(void);
SDL_GPUSampleCount surfaces_samples(void);
SDL_GPUTextureFormat surfaces_depth_format(void);

/* The targets the registers name. NULL when there is none. */
Surface *surface_color(const uint32_t *reg);
Surface *surface_depth(const uint32_t *reg);

/* The colour surface that holds this address, made from the game's memory when
 * `pitch` is not 0 and there is none yet. */
Surface *surface_at(uint32_t address, uint32_t pitch, uint32_t height);
/* The surface behind a texture the game has drawn itself, else NULL. */
Surface *surface_behind(const Texture *texture);

/* What to draw into. Without `keep` its contents are about to be cleared. */
SDL_GPUTexture *surface_target(Surface *surface, int keep);
/* The picture, when the pass that draws shall make it: a phone's card then neither stores nor loads all samples
 * once more only for that. Else NULL. */
SDL_GPUTexture *surface_resolved(const Surface *surface);
/* After each draw, and after a clear without one, which Adreno's driver makes no picture of. */
void surface_was_drawn(Surface *surface, int with_draw);
/* What to read from, with everything drawn so far. */
SDL_GPUTexture *surface_picture(Surface *surface);
/* The same, for writing to it directly. */
SDL_GPUTexture *surface_picture_to_change(Surface *surface);

/* Takes over what the game itself wrote to the surface's memory. */
void surface_refresh(Surface *surface);
/* The game wrote this rectangle just now. */
void surface_written(Surface *surface, uint32_t x, uint32_t y, uint32_t width, uint32_t height);
/* What to read from while the surface is drawn into. */
SDL_GPUTexture *surface_copy(Surface *surface);
/* Its pixels as 0xAARRGGBB from the card, `times` the game's size. Free them. */
uint32_t *surface_read(Surface *surface, uint32_t times);

/* The colour surfaces by number, NULL where there is none, up to surfaces_count(). */
Surface *surface_number(int number);
int surfaces_count(void);

void surfaces_next_frame(void);

#endif
