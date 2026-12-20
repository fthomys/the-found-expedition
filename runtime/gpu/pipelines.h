#ifndef FE_GPU_PIPELINES_H
#define FE_GPU_PIPELINES_H

#include <SDL3/SDL_gpu.h>

/* Everything a pipeline is made of, in the NV2A's values, which are OpenGL's.
 * Compared with memcmp: start with { 0 } and leave unused parts alone. */
typedef struct {
    SDL_GPUShader *vertex, *pixel;
    uint32_t stride, attribute_count;
    struct { uint32_t location, format, offset; } attribute[16];
    uint32_t primitive;                 /* SDL_GPUPrimitiveType */
    uint32_t lines;                     /* polygons as lines */
    uint32_t cull, front;               /* 0: draw both sides */
    uint32_t has_depth, depth_test, depth_write, depth_func, depth_clamp;
    uint32_t biased;
    float bias, bias_slope;
    uint32_t stencil_test, stencil_func, stencil_fail, stencil_zfail, stencil_zpass;
    uint32_t stencil_read, stencil_write;
    uint32_t blend, blend_source, blend_target, blend_equation;
    uint32_t color_mask;                /* SDL_GPUColorComponentFlags */
    uint32_t samples;                   /* SDL_GPUSampleCount of the targets */
} PipelineState;

/* NULL when the card refuses it, with the reason in the log. */
SDL_GPUGraphicsPipeline *pipeline_create(SDL_GPUDevice *device, const PipelineState *state);

#endif
