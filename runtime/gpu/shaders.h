#ifndef FE_GPU_SHADERS_H
#define FE_GPU_SHADERS_H

#include <stdint.h>

#include "text.h"

enum { VERTEX_CONSTANTS = 192, VERTEX_PROGRAM_SLOTS = 136 };

/* The uniform blocks "Draw" of the two shaders, in std140 layout. */
typedef struct {
    float screen[4];            /* 2 / width, 2 / height, 1 / deepest */
    float fog[4];               /* bias, scale, mode - 0x800, enabled */
    float point[4];             /* size, what to multiply it by */
    float wide[4];              /* what to multiply x by, what to add */
} VertexUniforms;

typedef struct {
    float factor0[8][4], factor1[8][4];
    float final0[4], final1[4];
    float fog_color[4];
    float texture_scale[4][4];  /* what makes a coordinate 0 to 1 */
    float border_color[4][4];
    float alpha_ref[4];
} PixelUniforms;

/* The number of instructions from `start` to the last one, 0 when the program
 * has no end, and the attributes it reads as a mask. */
uint32_t vertex_program_length(const uint32_t (*program)[4], uint32_t start);
uint32_t vertex_program_inputs(const uint32_t (*program)[4], uint32_t start);
/* Whether it reads a constant, named with its number in the program. */
int vertex_program_reads(const uint32_t (*program)[4], uint32_t start, uint32_t constant);
/* Whether it writes constants, which running it on the CPU would do as well. */
int vertex_program_writes_constants(const uint32_t (*program)[4], uint32_t start);
void vertex_shader_write(Text *out, const uint32_t (*program)[4], uint32_t start, int flat);

enum { TEXTURE_PLAIN, TEXTURE_CUBE, TEXTURE_VOLUME };
enum { BORDER_U = 1, BORDER_V = 2, BORDER_W = 4 };

/* What a pixel shader depends on. Compared with memcmp: unused parts stay 0. */
typedef struct {
    uint32_t color_icw[8], alpha_icw[8], color_ocw[8], alpha_ocw[8];
    uint32_t final0, final1, control, stage_program, clip_planes;
    uint32_t alpha_func;        /* 0: no test */
    uint32_t flat;
    uint32_t every_sample;      /* runs for each sample: holes in textures get smooth edges */
    struct {
        uint8_t kind;           /* TEXTURE_PLAIN, TEXTURE_CUBE or TEXTURE_VOLUME */
        uint8_t opaque;         /* alpha reads 1 */
        uint8_t alpha_kill;
        uint8_t border;         /* BORDER_U, BORDER_V and BORDER_W */
    } texture[4];
} PixelState;

/* Fills everything but `every_sample` and `texture`. */
void pixel_state_read(PixelState *state, const uint32_t *reg);
/* Whether texture stage `stage` samples a texture. The samplers are bound in
 * the order of the stages, without gaps. */
int pixel_stage_samples(uint32_t stage_program, int stage);
void pixel_shader_write(Text *out, const PixelState *state);

/* What the vertex shader hands to the pixel shader; `direction` is in or out,
 * and for the texture coordinates `coordinates`. */
void shader_varyings(Text *out, const char *direction, const char *coordinates, int flat);

#endif
