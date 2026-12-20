#ifndef FE_GPU_KNOWN_SHADERS_H
#define FE_GPU_KNOWN_SHADERS_H

#include <stddef.h>
#include <stdint.h>

#include "pipelines.h"
#include "shaders.h"

/* Every shader and pipeline that was made, each only once. What an earlier start needed, from
 * shaders.bin in the user folder, is made ahead of the game on threads of our own. */

typedef struct {
    SDL_GPUShader *shader;      /* NULL when it does not compile */
    uint32_t inputs;
    int flat;                   /* draws on the screen instead of in the world */
} VertexShader;

void known_start(SDL_GPUDevice *device);
/* Begins to make what is known. */
void known_prepare(const char *folder);

/* For the renderer's thread. They make what is missing and wait for what is being made. */
const VertexShader *known_vertex(const uint32_t (*program)[4], uint32_t start, uint32_t length, int flat);
SDL_GPUShader *known_pixel(const PixelState *state);
SDL_GPUGraphicsPipeline *known_pipeline(const PipelineState *state);

#endif
