#include "shaders.h"

#include <stdio.h>
#include <string.h>

#include "nv2a.h"

/* Register combiners: up to eight stages that mix registers, then a final one.
 * An input byte is register | alpha << 4 | mapping << 5. */

enum {
    STAGE_NONE, STAGE_PROJECT_2D, STAGE_PROJECT_3D, STAGE_CUBE_MAP, STAGE_PASS_THROUGH,
    STAGE_CLIP_PLANE
};

/* Bits 12 and up of an output word. */
enum {
    OUT_DOT_CD = 1, OUT_DOT_AB = 2, OUT_MUX = 4, OUT_SCALE = 0x38,
    OUT_CD_TO_ALPHA = 0x40, OUT_AB_TO_ALPHA = 0x80
};

static const char *const registers[16] = {
    "zero", "c0", "c1", "fog", "v0", "v1", "zero", "zero",
    "t0", "t1", "t2", "t3", "r0", "r1", "sum", "product"
};

static uint32_t stage_mode(uint32_t stage_program, int stage)
{
    return stage_program >> 5 * stage & 0x1F;
}

int pixel_stage_samples(uint32_t stage_program, int stage)
{
    uint32_t mode = stage_mode(stage_program, stage);

    return mode == STAGE_PROJECT_2D || mode == STAGE_PROJECT_3D || mode == STAGE_CUBE_MAP;
}

void pixel_state_read(PixelState *state, const uint32_t *reg)
{
    uint32_t stages = REG(SET_COMBINER_CONTROL) & 0xFF;

    memset(state, 0, sizeof *state);
    state->control = REG(SET_COMBINER_CONTROL);
    for (uint32_t i = 0; i < stages && i < 8; i++) {
        state->color_icw[i] = REG(SET_COMBINER_COLOR_ICW + 4 * i);
        state->alpha_icw[i] = REG(SET_COMBINER_ALPHA_ICW + 4 * i);
        state->color_ocw[i] = REG(SET_COMBINER_COLOR_OCW + 4 * i);
        state->alpha_ocw[i] = REG(SET_COMBINER_ALPHA_OCW + 4 * i);
    }
    state->final0 = REG(SET_COMBINER_SPECULAR_FOG_CW0);
    state->final1 = REG(SET_COMBINER_SPECULAR_FOG_CW1);
    state->stage_program = REG(SET_SHADER_STAGE_PROGRAM);
    for (int i = 0; i < 4; i++)
        if (stage_mode(state->stage_program, i) == STAGE_CLIP_PLANE)
            state->clip_planes = REG(SET_SHADER_CLIP_PLANE_MODE);
    if (REG(SET_ALPHA_TEST_ENABLE))
        state->alpha_func = REG(SET_ALPHA_FUNC);
    state->flat = REG(SET_SHADE_MODE) == 0x1D00;
}

/* One input byte as GLSL: a vec3 for the colours, a float for alpha. */
static void input_text(char out[80], uint32_t byte, int alpha)
{
    static const char *const mappings[8] = {
        "max(%s, 0.0)", "(1.0 - clamp(%s, 0.0, 1.0))", "(2.0 * max(%s, 0.0) - 1.0)",
        "(1.0 - 2.0 * max(%s, 0.0))", "(max(%s, 0.0) - 0.5)", "(0.5 - max(%s, 0.0))",
        "%s", "(-%s)"
    };
    const char *name = registers[byte & 0xF];
    char value[32];

    if (alpha)
        snprintf(value, sizeof value, "%s.%c", name, byte & 0x10 ? 'a' : 'b');
    else
        snprintf(value, sizeof value, byte & 0x10 ? "vec3(%s.a)" : "%s.rgb", name);
    snprintf(out, 80, mappings[byte >> 5 & 7], value);
}

/* Four inputs from the bytes of a word, highest first: a, b, c and d. */
static void write_inputs(Text *out, uint32_t word, int alpha)
{
    char text[80];

    for (int i = 0; i < 4; i++) {
        input_text(text, word >> (24 - 8 * i) & 0xFF, alpha);
        text_add(out, alpha ? "        float a%c = %s;\n" : "        vec3 %c = %s;\n",
                 "abcd"[i], text);
    }
}

static const char *scale_format(uint32_t flags)
{
    switch (flags & OUT_SCALE) {
    case 0x08: return "(%s - 0.5)";
    case 0x10: return "%s * 2.0";
    case 0x18: return "(%s - 0.5) * 2.0";
    case 0x20: return "%s * 4.0";
    case 0x30: return "%s * 0.5";
    default:   return "%s";
    }
}

static void write_result(Text *out, const char *type, const char *name, uint32_t flags,
                         const char *value)
{
    char scaled[80];

    snprintf(scaled, sizeof scaled, scale_format(flags), value);
    text_add(out, "        %s %s = clamp(%s, -1.0, 1.0);\n", type, name, scaled);
}

static void write_stage(Text *out, const PixelState *state, uint32_t stage)
{
    uint32_t control = state->control >> 8;
    uint32_t color = state->color_ocw[stage], alpha = state->alpha_ocw[stage];
    uint32_t color_flags = color >> 12, alpha_flags = alpha >> 12;

    text_add(out, "    {\n        c0 = factor0[%u];\n        c1 = factor1[%u];\n",
             control & 0x010 ? stage : 0, control & 0x100 ? stage : 0);
    text_add(out, control & 1 ? "        bool second = r0.a >= 0.5;\n"
                              : "        bool second = (int(r0.a * 255.0) & 1) != 0;\n");
    write_inputs(out, state->color_icw[stage], 0);
    write_inputs(out, state->alpha_icw[stage], 1);
    text_add(out, color_flags & OUT_DOT_AB ? "        vec3 first = vec3(dot(a, b));\n"
                                           : "        vec3 first = a * b;\n");
    text_add(out, color_flags & OUT_DOT_CD ? "        vec3 last = vec3(dot(c, d));\n"
                                           : "        vec3 last = c * d;\n");
    text_add(out, "        float alpha_first = aa * ab, alpha_last = ac * ad;\n");
    write_result(out, "vec3", "out_ab", color_flags, "first");
    write_result(out, "vec3", "out_cd", color_flags, "last");
    write_result(out, "vec3", "out_sum", color_flags,
                 color_flags & OUT_MUX ? "(second ? last : first)" : "(first + last)");
    write_result(out, "float", "alpha_ab", alpha_flags, "alpha_first");
    write_result(out, "float", "alpha_cd", alpha_flags, "alpha_last");
    write_result(out, "float", "alpha_sum", alpha_flags,
                 alpha_flags & OUT_MUX ? "(second ? alpha_last : alpha_first)"
                                       : "(alpha_first + alpha_last)");

    if (color >> 4 & 0xF)
        text_add(out, color_flags & OUT_AB_TO_ALPHA ? "        %s = vec4(out_ab, out_ab.b);\n"
                                                    : "        %s.rgb = out_ab;\n",
                 registers[color >> 4 & 0xF]);
    if (color & 0xF)
        text_add(out, color_flags & OUT_CD_TO_ALPHA ? "        %s = vec4(out_cd, out_cd.b);\n"
                                                    : "        %s.rgb = out_cd;\n",
                 registers[color & 0xF]);
    if (color >> 8 & 0xF)
        text_add(out, "        %s.rgb = out_sum;\n", registers[color >> 8 & 0xF]);
    if (alpha >> 4 & 0xF)
        text_add(out, "        %s.a = alpha_ab;\n", registers[alpha >> 4 & 0xF]);
    if (alpha & 0xF)
        text_add(out, "        %s.a = alpha_cd;\n", registers[alpha & 0xF]);
    if (alpha >> 8 & 0xF)
        text_add(out, "        %s.a = alpha_sum;\n", registers[alpha >> 8 & 0xF]);
    text_add(out, "        zero = vec4(0.0);\n    }\n");
}

static void write_final(Text *out, const PixelState *state)
{
    uint32_t flags = state->final1 & 0xFF;
    char text[80];

    if (!state->final0 && !state->final1) {
        text_add(out, "    result = r0;\n");
        return;
    }
    text_add(out, "    c0 = final0;\n    c1 = final1;\n");
    text_add(out, "    sum = vec4(%s + %s, 0.0);\n", flags & 0x40 ? "(1.0 - v1.rgb)" : "v1.rgb",
             flags & 0x20 ? "(1.0 - r0.rgb)" : "r0.rgb");
    if (flags & 0x80)
        text_add(out, "    sum = clamp(sum, 0.0, 1.0);\n");
    input_text(text, state->final1 >> 24, 0);
    text_add(out, "    vec3 e = %s;\n", text);
    input_text(text, state->final1 >> 16 & 0xFF, 0);
    text_add(out, "    vec3 f = %s;\n    product = vec4(e * f, 0.0);\n", text);
    for (int i = 0; i < 4; i++) {
        input_text(text, state->final0 >> (24 - 8 * i) & 0xFF, 0);
        text_add(out, "    vec3 %c = %s;\n", "abcd"[i], text);
    }
    input_text(text, state->final1 >> 8 & 0xFF, 1);
    text_add(out, "    result = vec4(d + mix(c, b, a), %s);\n", text);
}

static void write_texture(Text *out, const PixelState *state, int i)
{
    uint32_t mode = stage_mode(state->stage_program, i);

    switch (mode) {
    case STAGE_NONE:
        text_add(out, "    vec4 t%d = vec4(0.0, 0.0, 0.0, 1.0);\n", i);
        break;
    case STAGE_PROJECT_2D:
    case STAGE_PROJECT_3D:
    case STAGE_CUBE_MAP:
        if (state->texture[i].kind == TEXTURE_CUBE) {
            text_add(out, "    vec4 t%d = texture(texture%d, coord%d.xyz);\n", i, i, i);
        } else if (state->texture[i].kind == TEXTURE_VOLUME) {
            text_add(out, "    vec3 uv%d = coord%d.xyz / (coord%d.w != 0.0 ? coord%d.w : 1.0);\n", i, i, i, i);
            text_add(out, "    vec4 t%d = texture(texture%d, uv%d);\n", i, i, i);
        } else {
            text_add(out, "    vec2 uv%d = coord%d.xy / (coord%d.w != 0.0 ? coord%d.w : 1.0)"
                          " * texture_scale[%d].xy;\n", i, i, i, i, i);
            text_add(out, "    vec4 t%d = texture(texture%d, uv%d);\n", i, i, i);
        }
        if (state->texture[i].opaque)
            text_add(out, "    t%d.a = 1.0;\n", i);
        for (int axis = 0; axis < (state->texture[i].kind == TEXTURE_VOLUME ? 3 : 2); axis++)
            if (state->texture[i].border & 1 << axis)
                text_add(out, "    if (uv%d.%c < 0.0 || uv%d.%c > 1.0) t%d = border_color[%d];\n",
                         i, "xyz"[axis], i, "xyz"[axis], i, i);
        if (state->texture[i].alpha_kill)
            text_add(out, "    if (t%d.a == 0.0) discard;\n", i);
        break;
    case STAGE_PASS_THROUGH:
        text_add(out, "    vec4 t%d = clamp(coord%d, 0.0, 1.0);\n", i, i);
        break;
    case STAGE_CLIP_PLANE:
        text_add(out, "    vec4 t%d = vec4(0.0);\n", i);
        for (int j = 0; j < 4; j++)
            text_add(out, "    if (coord%d.%c %s 0.0) discard;\n", i, "xyzw"[j],
                     state->clip_planes >> (4 * i + j) & 1 ? ">=" : "<");
        break;
    default:
        fprintf(stderr, "[GPU] texture stage %d uses mode 0x%02X, not supported\n", i, mode);
        text_add(out, "    vec4 t%d = vec4(0.0);\n", i);
        break;
    }
}

void pixel_shader_write(Text *out, const PixelState *state)
{
    static const char *const tests[8] = {
        "false", "alpha < ref", "alpha == ref", "alpha <= ref",
        "alpha > ref", "alpha != ref", "alpha >= ref", "true"
    };
    uint32_t stages = state->control & 0xFF;
    int samplers = 0;

    text_add(out, "#version 450\n"
                  "layout(std140, set = 3, binding = 0) uniform Draw {\n"
                  "    vec4 factor0[8], factor1[8];\n"
                  "    vec4 final0, final1;\n"
                  "    vec4 fog_color;\n"
                  "    vec4 texture_scale[4];\n"
                  "    vec4 border_color[4];\n"
                  "    vec4 alpha_ref;\n"
                  "};\n"
                  "layout(location = 0) out vec4 result;\n");
    shader_varyings(out, "in", state->every_sample ? "sample in" : "in", (int)state->flat);
    for (int i = 0; i < 4; i++)
        if (pixel_stage_samples(state->stage_program, i))
            text_add(out, "layout(set = 2, binding = %d) uniform %s texture%d;\n", samplers++,
                     state->texture[i].kind == TEXTURE_CUBE     ? "samplerCube"
                     : state->texture[i].kind == TEXTURE_VOLUME ? "sampler3D"
                                                                : "sampler2D", i);
    text_add(out, "void main() {\n"
                  "    vec4 zero = vec4(0.0), c0, c1, sum, product, r1 = vec4(0.0);\n"
                  "    vec4 v0 = color0, v1 = color1, fog = vec4(fog_color.rgb, fog_amount);\n");
    for (int i = 0; i < 4; i++)
        write_texture(out, state, i);
    /* r0 starts with the first texture's alpha. */
    text_add(out, "    vec4 r0 = vec4(0.0, 0.0, 0.0, t0.a);\n");
    for (uint32_t i = 0; i < stages && i < 8; i++)
        write_stage(out, state, i);
    write_final(out, state);
    text_add(out, "    result = clamp(result, 0.0, 1.0);\n");
    if (state->alpha_func)
        text_add(out, "    int alpha = int(result.a * 255.0 + 0.5), ref = int(alpha_ref.x);\n"
                      "    if (!(%s)) discard;\n", tests[state->alpha_func & 7]);
    text_add(out, "}\n");
}
