#ifndef FE_GPU_NV2A_H
#define FE_GPU_NV2A_H

/* The methods of the NV2A's 3D class (0x97) the renderer reads, and the
 * formats they carry. Most enumerations are OpenGL's own values. */

#include <stdint.h>
#include <string.h>

enum {
    SET_SURFACE_CLIP_HORIZONTAL = 0x0200,   /* x | width << 16 */
    SET_SURFACE_CLIP_VERTICAL = 0x0204,
    SET_SURFACE_FORMAT = 0x0208,
    SET_SURFACE_PITCH = 0x020C,             /* colour | zeta << 16 */
    SET_SURFACE_COLOR_OFFSET = 0x0210,
    SET_SURFACE_ZETA_OFFSET = 0x0214,
    SET_COMBINER_ALPHA_ICW = 0x0260,
    SET_COMBINER_SPECULAR_FOG_CW0 = 0x0288,
    SET_COMBINER_SPECULAR_FOG_CW1 = 0x028C,
    SET_FOG_MODE = 0x029C,
    SET_FOG_ENABLE = 0x02A4,
    SET_FOG_COLOR = 0x02A8,                 /* red in the low byte */
    SET_WINDOW_CLIP_TYPE = 0x02B4,          /* 1: draw outside the rectangles */
    SET_WINDOW_CLIP_HORIZONTAL = 0x02C0,    /* 8 of them, first | last << 16 */
    SET_WINDOW_CLIP_VERTICAL = 0x02E0,
    SET_ALPHA_TEST_ENABLE = 0x0300,
    SET_BLEND_ENABLE = 0x0304,
    SET_CULL_FACE_ENABLE = 0x0308,
    SET_DEPTH_TEST_ENABLE = 0x030C,
    SET_POINT_SMOOTH_ENABLE = 0x031C,       /* what D3D calls point sprites */
    SET_STENCIL_TEST_ENABLE = 0x032C,
    SET_POLY_OFFSET_FILL_ENABLE = 0x0338,
    SET_ALPHA_FUNC = 0x033C,
    SET_ALPHA_REF = 0x0340,
    SET_BLEND_FUNC_SFACTOR = 0x0344,
    SET_BLEND_FUNC_DFACTOR = 0x0348,
    SET_BLEND_COLOR = 0x034C,
    SET_BLEND_EQUATION = 0x0350,
    SET_DEPTH_FUNC = 0x0354,
    SET_COLOR_MASK = 0x0358,
    SET_DEPTH_MASK = 0x035C,
    SET_STENCIL_MASK = 0x0360,
    SET_STENCIL_FUNC = 0x0364,
    SET_STENCIL_FUNC_REF = 0x0368,
    SET_STENCIL_FUNC_MASK = 0x036C,
    SET_STENCIL_OP_FAIL = 0x0370,
    SET_STENCIL_OP_ZFAIL = 0x0374,
    SET_STENCIL_OP_ZPASS = 0x0378,
    SET_SHADE_MODE = 0x037C,
    SET_POLYGON_OFFSET_SCALE_FACTOR = 0x0384,
    SET_POLYGON_OFFSET_BIAS = 0x0388,
    SET_FRONT_POLYGON_MODE = 0x038C,
    SET_CULL_FACE = 0x039C,
    SET_FRONT_FACE = 0x03A0,
    SET_POINT_SIZE = 0x043C,                /* eighths of a pixel */
    SET_FOG_PARAMS = 0x09C0,
    SET_FLAT_SHADE_OP = 0x09FC,             /* 1: the first vertex counts */
    SET_COMBINER_FACTOR0 = 0x0A60,
    SET_COMBINER_FACTOR1 = 0x0A80,
    SET_COMBINER_ALPHA_OCW = 0x0AA0,
    SET_COMBINER_COLOR_ICW = 0x0AC0,
    SET_LOGIC_OP_ENABLE = 0x17BC,
    SET_TWO_SIDE_LIGHT_EN = 0x17C4,
    SET_ZPASS_PIXEL_COUNT_ENABLE = 0x17CC,
    SET_SHADER_CLIP_PLANE_MODE = 0x17F8,
    SET_TEXTURE_OFFSET = 0x1B00,            /* + 0x40 for the next stage, as all below */
    SET_TEXTURE_FORMAT = 0x1B04,
    SET_TEXTURE_ADDRESS = 0x1B08,
    SET_TEXTURE_CONTROL0 = 0x1B0C,
    SET_TEXTURE_CONTROL1 = 0x1B10,          /* pitch << 16 */
    SET_TEXTURE_FILTER = 0x1B14,
    SET_TEXTURE_IMAGE_RECT = 0x1B1C,        /* height | width << 16 */
    SET_TEXTURE_PALETTE = 0x1B20,
    SET_TEXTURE_BORDER_COLOR = 0x1B24,
    SET_ZMIN_MAX_CONTROL = 0x1D78,
    SET_ZSTENCIL_CLEAR_VALUE = 0x1D8C,
    SET_COLOR_CLEAR_VALUE = 0x1D90,
    SET_CLEAR_RECT_HORIZONTAL = 0x1D98,     /* first | last << 16 */
    SET_CLEAR_RECT_VERTICAL = 0x1D9C,
    SET_SPECULAR_FOG_FACTOR = 0x1E20,
    SET_COMBINER_COLOR_OCW = 0x1E40,
    SET_COMBINER_CONTROL = 0x1E60,
    SET_SHADER_STAGE_PROGRAM = 0x1E70,
    SET_TRANSFORM_EXECUTION_MODE = 0x1E94,
    SET_TRANSFORM_PROGRAM_CXT_WRITE_EN = 0x1E98
};

#define REG(method) (reg[(method) / 4])

static inline float bits_to_float(uint32_t bits)
{
    float value;

    memcpy(&value, &bits, sizeof value);
    return value;
}

/* 0xAARRGGBB to red, green, blue, alpha. */
static inline void unpack_color(uint32_t argb, float out[4])
{
    out[0] = (float)(argb >> 16 & 0xFF) / 255.0f;
    out[1] = (float)(argb >> 8 & 0xFF) / 255.0f;
    out[2] = (float)(argb & 0xFF) / 255.0f;
    out[3] = (float)(argb >> 24) / 255.0f;
}

#endif
