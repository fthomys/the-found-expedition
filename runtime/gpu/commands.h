#ifndef FE_GPU_COMMANDS_H
#define FE_GPU_COMMANDS_H

/* Collects draws and their data and sends both to the card. A batch's uploads all run before its
 * draws: a texture that was already drawn with needs a commands_flush() before its contents change. */

#include <SDL3/SDL_gpu.h>

void commands_start(SDL_GPUDevice *device);

/* The command buffer being recorded. commands_number() changes with it. */
SDL_GPUCommandBuffer *commands_buffer(void);
uint32_t commands_number(void);

/* Makes sure that a draw's vertices and indices fit, which may flush. */
int commands_reserve(uint32_t vertex_bytes, uint32_t index_bytes);
/* Room for them, at `offset` in commands_vertices() and commands_indices(). */
void *commands_vertex_room(uint32_t size, uint32_t *offset);
void *commands_index_room(uint32_t size, uint32_t *offset);
SDL_GPUBuffer *commands_vertices(void);
SDL_GPUBuffer *commands_indices(void);

/* Room for a picture, copied to `region` before the recorded draws.
 * `row_pixels` is the width a row has in memory. */
void *commands_upload(const SDL_GPUTextureRegion *region, uint32_t size, uint32_t row_pixels);
/* Makes the smaller levels from the first after this batch's uploads. The
 * texture has to be one that can be drawn into. */
void commands_mipmaps(SDL_GPUTexture *texture);

typedef struct {
    SDL_GPUTexture *color, *depth;
    SDL_GPUTexture *resolved;   /* gets the picture of the samples when the pass ends; NULL for none */
    int clear_color, clear_depth, clear_stencil;
    float color_value[4], depth_value;
    uint8_t stencil_value;
} Targets;

/* The render pass, kept open while the targets stay the same. */
SDL_GPURenderPass *commands_pass(const Targets *targets);
/* How many were begun so far: a new one starts without any state. */
uint32_t commands_pass_number(void);
void commands_end_pass(void);

void commands_flush(void);
/* Flushes and waits until the card is done. */
void commands_finish(void);

#endif
