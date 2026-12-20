#include "pipelines.h"
#include "timing.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL_timer.h>

#include "hash.h"
#include "surfaces.h"

/* GL_NEVER is 0x200, and the order is the same. */
static SDL_GPUCompareOp compare(uint32_t func)
{
    return func >= 0x200 && func <= 0x207 ? (SDL_GPUCompareOp)(SDL_GPU_COMPAREOP_NEVER + func - 0x200)
                                          : SDL_GPU_COMPAREOP_ALWAYS;
}

static SDL_GPUStencilOp stencil(uint32_t op)
{
    switch (op) {
    case 0x0000: return SDL_GPU_STENCILOP_ZERO;
    case 0x1E01: return SDL_GPU_STENCILOP_REPLACE;
    case 0x1E02: return SDL_GPU_STENCILOP_INCREMENT_AND_CLAMP;
    case 0x1E03: return SDL_GPU_STENCILOP_DECREMENT_AND_CLAMP;
    case 0x150A: return SDL_GPU_STENCILOP_INVERT;
    case 0x8507: return SDL_GPU_STENCILOP_INCREMENT_AND_WRAP;
    case 0x8508: return SDL_GPU_STENCILOP_DECREMENT_AND_WRAP;
    default:     return SDL_GPU_STENCILOP_KEEP;
    }
}

static SDL_GPUBlendFactor factor(uint32_t value)
{
    switch (value) {
    case 0x0000: return SDL_GPU_BLENDFACTOR_ZERO;
    case 0x0001: return SDL_GPU_BLENDFACTOR_ONE;
    case 0x0300: return SDL_GPU_BLENDFACTOR_SRC_COLOR;
    case 0x0301: return SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_COLOR;
    case 0x0302: return SDL_GPU_BLENDFACTOR_SRC_ALPHA;
    case 0x0303: return SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    case 0x0304: return SDL_GPU_BLENDFACTOR_DST_ALPHA;
    case 0x0305: return SDL_GPU_BLENDFACTOR_ONE_MINUS_DST_ALPHA;
    case 0x0306: return SDL_GPU_BLENDFACTOR_DST_COLOR;
    case 0x0307: return SDL_GPU_BLENDFACTOR_ONE_MINUS_DST_COLOR;
    case 0x0308: return SDL_GPU_BLENDFACTOR_SRC_ALPHA_SATURATE;
    /* The constant's alpha is put into all its channels by the renderer. */
    case 0x8001: case 0x8003: return SDL_GPU_BLENDFACTOR_CONSTANT_COLOR;
    case 0x8002: case 0x8004: return SDL_GPU_BLENDFACTOR_ONE_MINUS_CONSTANT_COLOR;
    default:
        fprintf(stderr, "[GPU] blend factor 0x%04X is not supported\n", value);
        return SDL_GPU_BLENDFACTOR_ONE;
    }
}

static SDL_GPUBlendOp equation(uint32_t value)
{
    switch (value) {
    case 0x0000: case 0x8006: return SDL_GPU_BLENDOP_ADD;
    case 0x8007: return SDL_GPU_BLENDOP_MIN;
    case 0x8008: return SDL_GPU_BLENDOP_MAX;
    case 0x800A: return SDL_GPU_BLENDOP_SUBTRACT;
    case 0x800B: return SDL_GPU_BLENDOP_REVERSE_SUBTRACT;
    default:
        fprintf(stderr, "[GPU] blend equation 0x%04X is not supported\n", value);
        return SDL_GPU_BLENDOP_ADD;
    }
}

static SDL_GPUGraphicsPipeline *create(SDL_GPUDevice *device, const PipelineState *state)
{
    SDL_GPUVertexAttribute attributes[16];
    const SDL_GPUVertexBufferDescription vertices = { .pitch = state->stride };
    const SDL_GPUStencilOpState stencil_state = {
        .fail_op = stencil(state->stencil_fail), .pass_op = stencil(state->stencil_zpass),
        .depth_fail_op = stencil(state->stencil_zfail), .compare_op = compare(state->stencil_func)
    };
    SDL_GPUColorTargetDescription color = {
        .format = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM,
        .blend_state = {
            .enable_color_write_mask = true,
            .color_write_mask = (SDL_GPUColorComponentFlags)state->color_mask,
            .enable_blend = state->blend != 0
        }
    };
    SDL_GPUGraphicsPipelineCreateInfo info = {
        .vertex_shader = state->vertex, .fragment_shader = state->pixel,
        .vertex_input_state = {
            .vertex_buffer_descriptions = &vertices,
            .num_vertex_buffers = state->attribute_count ? 1 : 0,
            .vertex_attributes = attributes, .num_vertex_attributes = state->attribute_count
        },
        .primitive_type = (SDL_GPUPrimitiveType)state->primitive,
        .rasterizer_state = {
            .fill_mode = state->lines ? SDL_GPU_FILLMODE_LINE : SDL_GPU_FILLMODE_FILL,
            .cull_mode = state->cull == 0x0404 ? SDL_GPU_CULLMODE_FRONT
                       : state->cull ? SDL_GPU_CULLMODE_BACK : SDL_GPU_CULLMODE_NONE,
            .front_face = state->front == 0x0901 ? SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE
                                                 : SDL_GPU_FRONTFACE_CLOCKWISE,
            .enable_depth_bias = state->biased != 0,
            .depth_bias_constant_factor = state->bias,
            .depth_bias_slope_factor = state->bias_slope,
            .enable_depth_clip = !state->depth_clamp
        },
        .multisample_state = { .sample_count = (SDL_GPUSampleCount)state->samples },
        .depth_stencil_state = {
            .enable_depth_test = state->depth_test != 0,
            .enable_depth_write = state->depth_write != 0,
            .compare_op = compare(state->depth_func),
            .enable_stencil_test = state->stencil_test != 0,
            .front_stencil_state = stencil_state, .back_stencil_state = stencil_state,
            .compare_mask = (Uint8)state->stencil_read, .write_mask = (Uint8)state->stencil_write
        },
        .target_info = {
            .color_target_descriptions = &color, .num_color_targets = 1,
            .has_depth_stencil_target = state->has_depth != 0,
            .depth_stencil_format = state->has_depth ? surfaces_depth_format()
                                                     : SDL_GPU_TEXTUREFORMAT_INVALID
        }
    };
    const uint64_t start = timing_start();
    SDL_GPUGraphicsPipeline *pipeline;

    if (state->blend) {
        SDL_GPUColorTargetBlendState *blend = &color.blend_state;

        blend->src_color_blendfactor = blend->src_alpha_blendfactor = factor(state->blend_source);
        blend->dst_color_blendfactor = blend->dst_alpha_blendfactor = factor(state->blend_target);
        blend->color_blend_op = blend->alpha_blend_op = equation(state->blend_equation);
    }
    for (uint32_t i = 0; i < state->attribute_count; i++)
        attributes[i] = (SDL_GPUVertexAttribute){
            .location = state->attribute[i].location,
            .format = (SDL_GPUVertexElementFormat)state->attribute[i].format,
            .offset = state->attribute[i].offset
        };
    pipeline = SDL_CreateGPUGraphicsPipeline(device, &info);
    if (!pipeline)
        fprintf(stderr, "[GPU] pipeline: %s\n", SDL_GetError());
    if (getenv("FE_GPU_DEBUG"))
        fprintf(stderr, "[GPU] pipeline took %.1f ms\n", (double)(SDL_GetTicksNS() - start) / 1e6);
    timing_end(TIME_PIPELINES, start);
    return pipeline;
}

SDL_GPUGraphicsPipeline *pipeline_find(SDL_GPUDevice *device, const PipelineState *state)
{
    enum { PLACES = 4096 };
    static struct {
        PipelineState state;
        SDL_GPUGraphicsPipeline *pipeline;
        int used;
    } known[PLACES];
    static int count;
    uint32_t place = (uint32_t)hash_bytes(state, sizeof *state, 0) % PLACES;

    while (known[place].used) {
        if (!memcmp(&known[place].state, state, sizeof *state))
            return known[place].pipeline;
        place = (place + 1) % PLACES;
    }
    if (count == PLACES / 2) {
        fprintf(stderr, "[GPU] %d different pipelines, starting over\n", count);
        for (int i = 0; i < PLACES; i++)
            if (known[i].pipeline)
                SDL_ReleaseGPUGraphicsPipeline(device, known[i].pipeline);
        memset(known, 0, sizeof known);
        count = 0;
    }
    known[place].state = *state;
    known[place].used = 1;
    known[place].pipeline = create(device, state);
    count++;
    return known[place].pipeline;
}
