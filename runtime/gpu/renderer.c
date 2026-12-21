#include "gpu.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "commands.h"
#include "effects.h"
#include "hash.h"
#include "known_shaders.h"
#include "nv2a.h"
#include "nv2a_backend.h"
#include "pipelines.h"
#include "shader_compiler.h"
#include "shaders.h"
#include "surfaces.h"
#include "texture_packs.h"
#include "textures.h"
#include "timing.h"
#include "vertices.h"
#include "wide.h"

static SDL_GPUDevice *device;

/* What the open command buffer and render pass already have. */
static struct {
    uint32_t commands, pass;     /* their numbers */
    SDL_GPUGraphicsPipeline *pipeline;
    SDL_Rect scissor;
    SDL_FColor blend_color;
    uint8_t stencil_ref;
    int constants_sent, vertex_sent, pixel_sent;
    float constants[VERTEX_CONSTANTS][4];
    VertexUniforms vertex;
    PixelUniforms pixel;
} bound;

/* Says once that the game uses something the renderer does not do. */
static void missing(const char *what)
{
    static const char *told[32];

    for (int i = 0; i < 32; i++) {
        if (told[i] == what)
            return;
        if (!told[i]) {
            told[i] = what;
            fprintf(stderr, "[GPU] %s is not supported\n", what);
            return;
        }
    }
}

/* Shaders ----------------------------------------------------------------- */

static const VertexShader *vertex_shader(const Nv2aRawBatch *batch, int flat)
{
    static uint32_t revision;
    static int revision_flat;
    static const VertexShader *current;
    uint32_t length;

    if (current && revision == batch->program_revision && revision_flat == flat)
        return current;
    length = vertex_program_length(batch->program, batch->program_start);
    if (!length) {
        missing("a vertex program without an end");
        return NULL;
    }
    current = known_vertex(batch->program, batch->program_start, length, flat);
    revision = batch->program_revision;
    revision_flat = flat;
    return current;
}

static SDL_GPUShader *pixel_shader(const PixelState *state)
{
    static PixelState last;
    static SDL_GPUShader *shader;

    if (!shader || memcmp(&last, state, sizeof last)) {
        last = *state;
        shader = known_pixel(state);
    }
    return shader;
}

/* State from the registers ------------------------------------------------ */

static void read_pipeline(PipelineState *state, const uint32_t *reg, int has_depth)
{
    uint32_t mask = REG(SET_COLOR_MASK);

    state->lines = REG(SET_FRONT_POLYGON_MODE) == 0x1B01;
    if (REG(SET_CULL_FACE_ENABLE)) {
        state->cull = REG(SET_CULL_FACE);
        state->front = REG(SET_FRONT_FACE);
    }
    state->samples = surfaces_samples();
    state->has_depth = has_depth != 0;
    if (has_depth) {
        state->depth_test = REG(SET_DEPTH_TEST_ENABLE) != 0;
        state->depth_write = state->depth_test && REG(SET_DEPTH_MASK);
        state->depth_func = state->depth_test ? REG(SET_DEPTH_FUNC) : 0;
        if (REG(SET_STENCIL_TEST_ENABLE)) {
            state->stencil_test = 1;
            state->stencil_func = REG(SET_STENCIL_FUNC);
            state->stencil_fail = REG(SET_STENCIL_OP_FAIL);
            state->stencil_zfail = REG(SET_STENCIL_OP_ZFAIL);
            state->stencil_zpass = REG(SET_STENCIL_OP_ZPASS);
            state->stencil_read = REG(SET_STENCIL_FUNC_MASK) & 0xFF;
            state->stencil_write = REG(SET_STENCIL_MASK) & 0xFF;
        }
    }
    state->depth_clamp = REG(SET_ZMIN_MAX_CONTROL) >> 4 & 1;
    if (REG(SET_POLY_OFFSET_FILL_ENABLE)) {
        state->biased = 1;
        state->bias = bits_to_float(REG(SET_POLYGON_OFFSET_BIAS));
        state->bias_slope = bits_to_float(REG(SET_POLYGON_OFFSET_SCALE_FACTOR));
    }
    if (REG(SET_BLEND_ENABLE)) {
        state->blend = 1;
        state->blend_source = REG(SET_BLEND_FUNC_SFACTOR);
        state->blend_target = REG(SET_BLEND_FUNC_DFACTOR);
        state->blend_equation = REG(SET_BLEND_EQUATION);
    }
    state->color_mask = (mask & 0x00010000 ? SDL_GPU_COLORCOMPONENT_R : 0u)
                      | (mask & 0x00000100 ? SDL_GPU_COLORCOMPONENT_G : 0u)
                      | (mask & 0x00000001 ? SDL_GPU_COLORCOMPONENT_B : 0u)
                      | (mask & 0x01000000 ? SDL_GPU_COLORCOMPONENT_A : 0u);
    if (REG(SET_LOGIC_OP_ENABLE))
        missing("a logic operation");
    if (REG(SET_TWO_SIDE_LIGHT_EN))
        missing("two-sided lighting");
    if (REG(SET_ZPASS_PIXEL_COUNT_ENABLE))
        missing("a visibility test");
}

/* The surface clip and the first window clip, in the game's pixels. */
static SDL_Rect clip_area(const uint32_t *reg, const Surface *surface)
{
    uint32_t horizontal = REG(SET_SURFACE_CLIP_HORIZONTAL);
    uint32_t vertical = REG(SET_SURFACE_CLIP_VERTICAL);
    SDL_Rect clip = {
        (int)(horizontal & 0xFFFF), (int)(vertical & 0xFFFF),
        (int)(horizontal >> 16), (int)(vertical >> 16)
    };
    const SDL_Rect whole = { 0, 0, (int)surface->width, (int)surface->height };

    if (REG(SET_WINDOW_CLIP_TYPE)) {
        missing("a window clip that draws outside");
    } else if (REG(SET_WINDOW_CLIP_HORIZONTAL) | REG(SET_WINDOW_CLIP_VERTICAL)) {
        uint32_t x = REG(SET_WINDOW_CLIP_HORIZONTAL), y = REG(SET_WINDOW_CLIP_VERTICAL);
        const SDL_Rect window = {
            (int)(x & 0xFFFF), (int)(y & 0xFFFF),
            (int)(x >> 16) - (int)(x & 0xFFFF) + 1, (int)(y >> 16) - (int)(y & 0xFFFF) + 1
        };

        for (int i = 1; i < 8; i++)
            if (REG(SET_WINDOW_CLIP_HORIZONTAL + 4 * i))
                missing("more than one window clip");
        if (!SDL_GetRectIntersection(&clip, &window, &clip))
            clip.w = clip.h = 0;
    }
    if (!SDL_GetRectIntersection(&clip, &whole, &clip))
        clip.w = clip.h = 0;
    return clip;
}

static void read_vertex_uniforms(VertexUniforms *out, const uint32_t *reg, const Surface *surface)
{
    int deep = (REG(SET_SURFACE_FORMAT) >> 4 & 0xF) != 1;

    memset(out, 0, sizeof *out);
    out->screen[0] = 2.0f / (float)surface->width;
    out->screen[1] = 2.0f / (float)surface->height;
    out->screen[2] = 1.0f / (deep ? 16777215.0f : 65535.0f);
    if (REG(SET_FOG_ENABLE)) {
        out->fog[0] = bits_to_float(REG(SET_FOG_PARAMS));
        out->fog[1] = bits_to_float(REG(SET_FOG_PARAMS + 4));
        out->fog[2] = (float)(REG(SET_FOG_MODE) - 0x800u);
        out->fog[3] = 1.0f;
    }
    out->point[0] = (float)REG(SET_POINT_SIZE) / 8.0f;
    out->point[1] = (float)surfaces_scale();
}

static void read_pixel_uniforms(PixelUniforms *out, const uint32_t *reg)
{
    uint32_t fog = REG(SET_FOG_COLOR);

    for (int i = 0; i < 8; i++) {
        unpack_color(REG(SET_COMBINER_FACTOR0 + 4 * i), out->factor0[i]);
        unpack_color(REG(SET_COMBINER_FACTOR1 + 4 * i), out->factor1[i]);
    }
    unpack_color(REG(SET_SPECULAR_FOG_FACTOR), out->final0);
    unpack_color(REG(SET_SPECULAR_FOG_FACTOR + 4), out->final1);
    /* Red is in the low byte here. */
    unpack_color((fog & 0xFF00FF00u) | (fog & 0xFF) << 16 | (fog >> 16 & 0xFF), out->fog_color);
    out->alpha_ref[0] = (float)(REG(SET_ALPHA_REF) & 0xFF);
}

/* Textures ---------------------------------------------------------------- */

static SDL_GPUTexture *blank(void)
{
    static SDL_GPUTexture *texture;
    const SDL_GPUTextureCreateInfo info = {
        .type = SDL_GPU_TEXTURETYPE_2D, .format = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM,
        .usage = SDL_GPU_TEXTUREUSAGE_SAMPLER,
        .width = 1, .height = 1, .layer_count_or_depth = 1, .num_levels = 1
    };
    SDL_GPUTextureRegion region = { .w = 1, .h = 1, .d = 1 };

    if (!texture) {
        texture = SDL_CreateGPUTexture(device, &info);
        region.texture = texture;
        *(uint32_t *)commands_upload(&region, 4, 1) = 0xFFFFFFFFu;
    }
    return texture;
}

/* `first` becomes what the first stage shows, unless the game drew it itself. */
static uint32_t read_textures(const uint32_t *reg, const Surface *target, PixelState *state,
                              PixelUniforms *uniforms, SDL_GPUTextureSamplerBinding *bindings,
                              Texture *first)
{
    uint32_t count = 0;

    for (int i = 0; i < 4; i++) {
        const uint32_t at = 0x40u * (uint32_t)i;
        SDL_GPUTexture *picture = NULL;
        Texture texture;
        Surface *surface;

        if (!pixel_stage_samples(state->stage_program, i))
            continue;
        texture_read(&texture, reg, i);
        uniforms->texture_scale[i][0] = uniforms->texture_scale[i][1] = 1.0f;
        surface = texture.cube || texture.depth > 1 ? NULL : surface_behind(&texture);
        if (!i && !surface)
            *first = texture;
        if (surface) {
            surface_refresh(surface);
            surface->used = target->used;
            picture = surface == target ? surface_copy(surface) : surface_picture(surface);
            texture.width = surface->width;
            texture.height = surface->height;
        } else if (REG(SET_TEXTURE_CONTROL0 + at) & 0x40000000u) {
            picture = texture_picture(&texture);
        }
        if (picture && texture_is_linear(texture.format)) {
            uniforms->texture_scale[i][0] = 1.0f / (float)texture.width;
            uniforms->texture_scale[i][1] = 1.0f / (float)texture.height;
        }
        state->texture[i].kind = !picture ? TEXTURE_PLAIN
                               : texture.cube ? TEXTURE_CUBE : texture.depth > 1 ? TEXTURE_VOLUME : TEXTURE_PLAIN;
        state->texture[i].opaque = (uint8_t)texture_is_opaque(texture.format);
        state->texture[i].alpha_kill = REG(SET_TEXTURE_CONTROL0 + at) >> 2 & 1;
        if (REG(SET_TEXTURE_FORMAT + at) & 8) {
            uint32_t address = REG(SET_TEXTURE_ADDRESS + at);

            state->texture[i].border = (uint8_t)(((address & 0xF) == 4 ? BORDER_U : 0)
                                                 | ((address >> 8 & 0xF) == 4 ? BORDER_V : 0)
                                                 | ((address >> 16 & 0xF) == 4 ? BORDER_W : 0));
            unpack_color(REG(SET_TEXTURE_BORDER_COLOR + at), uniforms->border_color[i]);
        }
        bindings[count].texture = picture ? picture : blank();
        bindings[count++].sampler = texture_sampler(reg, i);
    }
    return count;
}

/* Leaves and grass are rectangles whose texture has holes. Anti-aliasing only
 * sees the rectangle's edges, so their shader runs for every sample. Where
 * blending already softens the holes' edges it is not worth that. */
static uint32_t has_holes(const uint32_t *reg, const PixelState *state)
{
    enum { HARD_EDGE = 0x20 };
    uint32_t limit = REG(SET_ALPHA_REF) & 0xFF;

    return surfaces_samples() != SDL_GPU_SAMPLECOUNT_1 && state->alpha_func
           && (!REG(SET_BLEND_ENABLE) || limit >= HARD_EDGE);
}

/* Drawing ----------------------------------------------------------------- */

static SDL_GPURenderPass *begin_pass(const Targets *targets, const Surface *surface)
{
    SDL_GPURenderPass *pass = commands_pass(targets);
    uint32_t commands = commands_number();

    if (commands != bound.commands)
        bound.constants_sent = bound.vertex_sent = bound.pixel_sent = 0;
    if (commands_pass_number() != bound.pass) {
        const SDL_GPUViewport viewport = {
            0, 0, (float)(surface->width * surfaces_scale()),
            (float)(surface->height * surfaces_scale()), 0, 1
        };

        SDL_SetGPUViewport(pass, &viewport);
        bound.pipeline = NULL;
        bound.scissor.w = -1;
        bound.blend_color.a = -1.0f;
        bound.stencil_ref = 0;
        SDL_SetGPUStencilReference(pass, 0);
    }
    bound.commands = commands;
    bound.pass = commands_pass_number();
    return pass;
}

static void set_scissor(SDL_GPURenderPass *pass, SDL_Rect area)
{
    int scale = (int)surfaces_scale();

    area = (SDL_Rect){ area.x * scale, area.y * scale, area.w * scale, area.h * scale };
    if (!SDL_RectsEqual(&area, &bound.scissor))
        SDL_SetGPUScissor(pass, &area);
    bound.scissor = area;
}

static void set_blend_color(SDL_GPURenderPass *pass, const uint32_t *reg)
{
    SDL_FColor color;

    unpack_color(REG(SET_BLEND_COLOR), &color.r);
    if (REG(SET_BLEND_FUNC_SFACTOR) == 0x8003 || REG(SET_BLEND_FUNC_SFACTOR) == 0x8004
        || REG(SET_BLEND_FUNC_DFACTOR) == 0x8003 || REG(SET_BLEND_FUNC_DFACTOR) == 0x8004)
        color.r = color.g = color.b = color.a;
    if (memcmp(&color, &bound.blend_color, sizeof color))
        SDL_SetGPUBlendConstants(pass, color);
    bound.blend_color = color;
}

static void send_uniforms(const Nv2aRawBatch *batch, const VertexUniforms *vertex,
                          const PixelUniforms *pixel)
{
    SDL_GPUCommandBuffer *commands = commands_buffer();

    if (!bound.constants_sent
        || memcmp(bound.constants, batch->constants, sizeof bound.constants)) {
        memcpy(bound.constants, batch->constants, sizeof bound.constants);
        SDL_PushGPUVertexUniformData(commands, 0, bound.constants, sizeof bound.constants);
        bound.constants_sent = 1;
    }
    if (!bound.vertex_sent || memcmp(&bound.vertex, vertex, sizeof *vertex)) {
        bound.vertex = *vertex;
        SDL_PushGPUVertexUniformData(commands, 1, vertex, sizeof *vertex);
        bound.vertex_sent = 1;
    }
    if (!bound.pixel_sent || memcmp(&bound.pixel, pixel, sizeof *pixel)) {
        bound.pixel = *pixel;
        SDL_PushGPUFragmentUniformData(commands, 0, pixel, sizeof *pixel);
        bound.pixel_sent = 1;
    }
}

/* FE_GPU_BATCHES=FILE lists what the frame after each screenshot draws. */
static FILE *batch_list;

static void list_batch(const Nv2aRawBatch *batch, const uint32_t *reg)
{
    uint32_t length = vertex_program_length(batch->program, batch->program_start);

    fprintf(batch_list, "draw target %08X program %08X depth %u%u func %X blend %u clip %08X %08X\n",
            REG(SET_SURFACE_COLOR_OFFSET),
            (uint32_t)hash_bytes(batch->program[batch->program_start], 16ull * length, 0),
            REG(SET_DEPTH_TEST_ENABLE), REG(SET_DEPTH_MASK), REG(SET_DEPTH_FUNC),
            REG(SET_BLEND_ENABLE), REG(SET_SURFACE_CLIP_HORIZONTAL), REG(SET_SURFACE_CLIP_VERTICAL));
    fprintf(batch_list, "  alpha %u %X %02X blend %X %X %X %08X mask %08X stencil %u %X %02X %02X %X %X %X %02X\n",
            REG(SET_ALPHA_TEST_ENABLE), REG(SET_ALPHA_FUNC), REG(SET_ALPHA_REF), REG(SET_BLEND_FUNC_SFACTOR),
            REG(SET_BLEND_FUNC_DFACTOR), REG(SET_BLEND_EQUATION), REG(SET_BLEND_COLOR), REG(SET_COLOR_MASK),
            REG(SET_STENCIL_TEST_ENABLE), REG(SET_STENCIL_FUNC), REG(SET_STENCIL_FUNC_REF),
            REG(SET_STENCIL_FUNC_MASK), REG(SET_STENCIL_OP_FAIL), REG(SET_STENCIL_OP_ZFAIL),
            REG(SET_STENCIL_OP_ZPASS), REG(SET_STENCIL_MASK));
    fprintf(batch_list, "  stages %08X\n", REG(SET_SHADER_STAGE_PROGRAM));
    for (int i = 0; i < 4; i++)
        if (pixel_stage_samples(REG(SET_SHADER_STAGE_PROGRAM), i)) {
            Texture texture;

            texture_read(&texture, reg, i);
            /* The whole word: its dimensions and depth are not read anywhere else yet. */
            fprintf(batch_list, "  texture %d %08X %ux%u format %02X word %08X\n", i, texture.address,
                    texture.width, texture.height, texture.format, REG(SET_TEXTURE_FORMAT + 0x40u * (uint32_t)i));
        }
    /* Direct3D calls the 96th constant the first. */
    for (int i = 0; i < 96; i++) {
        const float *c = batch->constants[96 + i];

        if (!c[0] && !c[1] && !c[2] && !c[3])
            continue;
        fprintf(batch_list, "  c%d %g %g %g %g\n", i, c[0], c[1], c[2], c[3]);
    }
}

/* The surface the world was drawn into this frame, and whether the effects ran on it. */
static struct {
    Surface *world;
    int done;
} effects_frame;

/* The effects go onto the world at the first draw of the display or of anything
 * flat after it, such as a fade or the copy to the screen. */
static void use_effects(const Nv2aRawBatch *batch, Surface *color, int flat, uint32_t depth_test)
{
    enum { SMALLEST_WORLD = 320 };

    if (!flat && !wide_is_display(batch)) {
        if (depth_test && color->width >= SMALLEST_WORLD)
            effects_frame.world = color;
        return;
    }
    if (!effects_frame.world || effects_frame.done || !effects_on())
        return;
    effects_apply(effects_frame.world);
    effects_frame.done = 1;
    bound.pipeline = NULL;
    bound.constants_sent = bound.vertex_sent = bound.pixel_sent = 0;
}

static void draw(const Nv2aRawBatch *batch)
{
    const uint32_t *reg = nv2a_registers();
    PipelineState state;
    PixelState pixel_state;
    PixelUniforms pixel_uniforms;
    VertexUniforms vertex_uniforms;
    SDL_GPUTextureSamplerBinding textures[4];
    SDL_GPUGraphicsPipeline *pipeline;
    SDL_GPURenderPass *pass;
    const VertexShader *vertex;
    VertexRange range;
    Surface *color, *depth;
    SDL_Rect clip;
    Targets targets = { 0 };
    uint32_t texture_count;
    Texture first = { 0 };
    WideChange change;

    if ((REG(SET_TRANSFORM_EXECUTION_MODE) & 3) != 2) {
        missing("the fixed vertex pipeline");
        return;
    }
    if (batch_list)
        list_batch(batch, reg);
    color = surface_color(reg);
    if (!color) {
        missing("a draw without a colour surface");
        return;
    }
    depth = surface_depth(reg);
    clip = clip_area(reg, color);
    if (!clip.w || !clip.h)
        return;

    memset(&state, 0, sizeof state);
    memset(&pixel_uniforms, 0, sizeof pixel_uniforms);
    pixel_state_read(&pixel_state, reg);
    vertex = vertex_shader(batch, (int)pixel_state.flat);
    if (!vertex || !vertex->shader)
        return;
    surface_refresh(color);
    texture_count = read_textures(reg, color, &pixel_state, &pixel_uniforms, textures,
                                  &first);
    pixel_state.every_sample = has_holes(reg, &pixel_state);
    read_vertex_uniforms(&vertex_uniforms, reg, color);
    change = wide_change(batch, vertex->flat, first.width ? &first : NULL);
    vertex_uniforms.wide[0] = change.scale;
    vertex_uniforms.wide[1] = change.offset;
    read_pixel_uniforms(&pixel_uniforms, reg);
    read_pipeline(&state, reg, depth != NULL);
    state.vertex = vertex->shader;
    state.pixel = pixel_shader(&pixel_state);
    /* After the textures: they can flush, and the vertices have to stay in the
     * buffers that are bound. */
    if (!state.pixel || !vertices_write(batch, vertex->inputs, &state, &range))
        return;
    use_effects(batch, color, vertex->flat, state.depth_test);
    targets.color = surface_target(color, 1);
    targets.depth = depth ? surface_target(depth, 1) : NULL;
    pipeline = known_pipeline(&state);
    if (!pipeline)
        return;

    pass = begin_pass(&targets, color);
    set_scissor(pass, clip);
    if (pipeline != bound.pipeline)
        SDL_BindGPUGraphicsPipeline(pass, pipeline);
    bound.pipeline = pipeline;
    if (state.blend)
        set_blend_color(pass, reg);
    if (state.stencil_test && bound.stencil_ref != (uint8_t)REG(SET_STENCIL_FUNC_REF)) {
        bound.stencil_ref = (uint8_t)REG(SET_STENCIL_FUNC_REF);
        SDL_SetGPUStencilReference(pass, bound.stencil_ref);
    }
    send_uniforms(batch, &vertex_uniforms, &pixel_uniforms);
    if (texture_count)
        SDL_BindGPUFragmentSamplers(pass, 0, textures, texture_count);
    SDL_BindGPUVertexBuffers(pass, 0, &(SDL_GPUBufferBinding){ commands_vertices(),
                                                               range.vertex_offset }, 1);
    SDL_BindGPUIndexBuffer(pass, &(SDL_GPUBufferBinding){ commands_indices(), range.index_offset },
                           range.wide ? SDL_GPU_INDEXELEMENTSIZE_32BIT
                                      : SDL_GPU_INDEXELEMENTSIZE_16BIT);
    SDL_DrawGPUIndexedPrimitives(pass, range.index_count, 1, 0, 0, 0);
    color->drawn = 1;
    if (depth)
        depth->drawn = 1;
}

/* Clearing ---------------------------------------------------------------- */

enum { CLEAR_DEPTH = 1, CLEAR_STENCIL = 2, CLEAR_COLORS = 0xF0 };

/* A part of the surface is cleared with a triangle inside the scissor. */
static void draw_batch(const Nv2aRawBatch *batch)
{
    const uint64_t start = timing_start();

    draw(batch);
    timing_end(TIME_DRAWING, start);
}

static void clear_part(const Targets *targets, const Surface *surface, SDL_Rect area,
                       uint32_t color_mask)
{
    static SDL_GPUShader *vertex, *pixel;
    Targets keep = { .color = targets->color, .depth = targets->depth };
    const float depth[4] = { targets->depth_value };
    PipelineState state;
    SDL_GPURenderPass *pass;

    if (!vertex) {
        vertex = shader_compile(device, SDL_GPU_SHADERSTAGE_VERTEX,
            "#version 450\n"
            "layout(std140, set = 1, binding = 0) uniform Clear { vec4 depth; };\n"
            "void main() {\n"
            "    gl_Position = vec4(gl_VertexIndex == 1 ? 3.0 : -1.0,\n"
            "                       gl_VertexIndex == 2 ? 3.0 : -1.0, depth.x, 1.0);\n"
            "}\n", 0, 1);
        pixel = shader_compile(device, SDL_GPU_SHADERSTAGE_FRAGMENT,
            "#version 450\n"
            "layout(std140, set = 3, binding = 0) uniform Clear { vec4 color; };\n"
            "layout(location = 0) out vec4 result;\n"
            "void main() { result = color; }\n", 0, 1);
    }
    if (!vertex || !pixel)
        return;
    memset(&state, 0, sizeof state);
    state.vertex = vertex;
    state.pixel = pixel;
    state.primitive = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    state.has_depth = targets->depth != NULL;
    state.depth_test = state.depth_write = (uint32_t)targets->clear_depth;
    state.color_mask = color_mask;
    state.samples = surfaces_samples();
    state.stencil_test = (uint32_t)targets->clear_stencil;
    if (targets->clear_stencil) {
        state.stencil_fail = state.stencil_zfail = state.stencil_zpass = 0x1E01;
        state.stencil_read = state.stencil_write = 0xFF;
    }
    pass = begin_pass(&keep, surface);
    set_scissor(pass, area);
    SDL_BindGPUGraphicsPipeline(pass, known_pipeline(&state));
    SDL_SetGPUStencilReference(pass, targets->stencil_value);
    SDL_PushGPUVertexUniformData(commands_buffer(), 0, depth, sizeof depth);
    SDL_PushGPUFragmentUniformData(commands_buffer(), 0, targets->color_value,
                                   sizeof targets->color_value);
    SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
    bound.pipeline = NULL;
    bound.stencil_ref = targets->stencil_value;
    bound.constants_sent = bound.pixel_sent = 0;
}

static void clear(uint32_t flags)
{
    const uint32_t *reg = nv2a_registers();
    uint32_t x = REG(SET_CLEAR_RECT_HORIZONTAL), y = REG(SET_CLEAR_RECT_VERTICAL);
    uint32_t value = REG(SET_ZSTENCIL_CLEAR_VALUE);
    int deep = (REG(SET_SURFACE_FORMAT) >> 4 & 0xF) != 1;
    Surface *color = surface_color(reg), *depth = surface_depth(reg);
    Targets targets = { 0 };
    uint32_t color_mask = (flags & 0x10 ? SDL_GPU_COLORCOMPONENT_R : 0u)
                        | (flags & 0x20 ? SDL_GPU_COLORCOMPONENT_G : 0u)
                        | (flags & 0x40 ? SDL_GPU_COLORCOMPONENT_B : 0u)
                        | (flags & 0x80 ? SDL_GPU_COLORCOMPONENT_A : 0u);
    int whole;
    SDL_Rect area, rect = {
        (int)(x & 0xFFFF), (int)(y & 0xFFFF),
        (int)(x >> 16) - (int)(x & 0xFFFF) + 1, (int)(y >> 16) - (int)(y & 0xFFFF) + 1
    };

    if (!color)
        return;
    area = (SDL_Rect){ 0, 0, (int)color->width, (int)color->height };
    if (!SDL_GetRectIntersection(&area, &rect, &area))
        return;
    surface_refresh(color);
    targets.clear_color = color_mask != 0;
    targets.clear_depth = depth && flags & CLEAR_DEPTH;
    targets.clear_stencil = depth && deep && flags & CLEAR_STENCIL;
    unpack_color(REG(SET_COLOR_CLEAR_VALUE), targets.color_value);
    targets.depth_value = deep ? (float)(value >> 8) / 16777215.0f
                               : (float)(value & 0xFFFF) / 65535.0f;
    targets.stencil_value = (uint8_t)value;
    if (!targets.clear_color && !targets.clear_depth && !targets.clear_stencil)
        return;

    whole = area.w == (int)color->width && area.h == (int)color->height
            && (!color_mask || color_mask == 0xF);
    targets.color = surface_target(color, !whole || !color_mask);
    targets.depth = depth ? surface_target(depth, 1) : NULL;
    if (whole)
        begin_pass(&targets, color);
    else
        clear_part(&targets, color, area, color_mask);
    color->drawn |= targets.clear_color;
    if (depth)
        depth->drawn = 1;
}

/* Copies of the 2D blitter ------------------------------------------------ */

static SDL_GPUBlitRegion region_of(const Surface *surface, SDL_GPUTexture *picture,
                                   uint32_t address, const Nv2aCopy *copy)
{
    uint32_t scale = surfaces_scale(), from = address - surface->address;

    return (SDL_GPUBlitRegion){
        .texture = picture,
        .x = from % surface->pitch / surface->bytes * scale, .y = from / surface->pitch * scale,
        .w = copy->width * scale, .h = copy->height * scale
    };
}

/* What was drawn on the card goes back to the game's memory. */
static void read_back(Surface *source, const Nv2aCopy *copy)
{
    extern ptrdiff_t g_xbox_mem_offset;
    uint32_t from = copy->source - source->address;
    uint32_t x = from % source->pitch / source->bytes, y = from / source->pitch;
    uint32_t *pixels = surface_read(source, 1);

    for (uint32_t row = 0; pixels && row < copy->height && y + row < source->height; row++) {
        const uint32_t *in = pixels + (y + row) * source->width + x;
        uint8_t *out = (uint8_t *)((uintptr_t)copy->target + g_xbox_mem_offset)
                       + (size_t)row * copy->target_pitch;

        for (uint32_t i = 0; i < copy->width && x + i < source->width; i++) {
            uint32_t p = in[i];

            if (copy->bytes_per_pixel == 4)
                ((uint32_t *)out)[i] = p;
            else
                ((uint16_t *)out)[i] = (uint16_t)((p >> 8 & 0xF800) | (p >> 5 & 0x07E0)
                                                  | (p >> 3 & 0x001F));
        }
    }
    free(pixels);
}

static int copy_pixels(const Nv2aCopy *copy)
{
    Surface *source = surface_at(copy->source, 0, 0), *target = surface_at(copy->target, 0, 0);

    if (!source || !source->drawn || source->bytes != copy->bytes_per_pixel)
        return 0;
    surface_refresh(source);
    if (target && target != source && target->bytes == source->bytes
        && target->pitch == copy->target_pitch) {
        SDL_GPUBlitInfo info = { .load_op = SDL_GPU_LOADOP_LOAD };

        surface_refresh(target);
        info.source = region_of(source, surface_picture(source), copy->source, copy);
        info.destination = region_of(target, surface_picture_to_change(target), copy->target, copy);
        commands_end_pass();
        SDL_BlitGPUTexture(commands_buffer(), &info);
        target->drawn = 1;
        return 1;
    }
    read_back(source, copy);
    return 1;
}

static void copied(const Nv2aCopy *copy)
{
    Surface *target = surface_at(copy->target, 0, 0);
    uint32_t from;

    if (!target || target->pitch != copy->target_pitch || target->bytes != copy->bytes_per_pixel)
        return;
    from = copy->target - target->address;
    surface_written(target, from % target->pitch / target->bytes, from / target->pitch,
                    copy->width, copy->height);
}

/* Finished frames --------------------------------------------------------- */

enum { FRAMES = 3 };

static struct {
    SDL_Mutex *lock;
    GpuFrame frame[FRAMES];
    int newest, shown;          /* -1: none */
    int unseen;
    void (*on_frame)(void);
} output = { .newest = -1, .shown = -1 };

static char screenshot_path[1200];

static void write_bmp(const char *path, const uint32_t *pixels, uint32_t width, uint32_t height)
{
    SDL_Surface *image = SDL_CreateSurfaceFrom((int)width, (int)height, SDL_PIXELFORMAT_XRGB8888,
                                               (void *)pixels, (int)width * 4);
    SDL_Surface *plain = SDL_ConvertSurface(image, SDL_PIXELFORMAT_BGR24);

    if (!plain || !SDL_SaveBMP(plain, path))
        fprintf(stderr, "[GPU] cannot write %s: %s\n", path, SDL_GetError());
    SDL_DestroySurface(plain);
    SDL_DestroySurface(image);
}

/* In the game's size, so that runs can be compared, or with FE_GPU_FULL_SHOTS=1
 * as it was drawn. */
static void save_surface(Surface *surface, const char *path)
{
    const uint32_t times = getenv("FE_GPU_FULL_SHOTS") ? surfaces_scale() : 1;
    uint32_t *pixels = surface_read(surface, times);

    if (pixels)
        write_bmp(path, pixels, surface->width * times, surface->height * times);
    free(pixels);
}

/* FE_GPU_SURFACES=DIR keeps the latest picture of everything the game draws
 * into, taken together with each screenshot. */
static void save_all_surfaces(void)
{
    const char *folder = getenv("FE_GPU_SURFACES");
    char path[1200];

    for (int i = 0; folder && i < surfaces_count(); i++) {
        Surface *surface = surface_number(i);

        if (!surface)
            continue;
        snprintf(path, sizeof path, "%s/surface-%08X.bmp", folder, surface->address);
        save_surface(surface, path);
    }
}

void gpu_screenshot(const char *path)
{
    SDL_LockMutex(output.lock);
    SDL_strlcpy(screenshot_path, path, sizeof screenshot_path);
    SDL_UnlockMutex(output.lock);
}

void gpu_on_frame(void (*function)(void))
{
    output.on_frame = function;
}

int gpu_take_frame(GpuFrame *frame)
{
    int taken;

    SDL_LockMutex(output.lock);
    taken = output.unseen;
    if (output.newest >= 0) {
        output.shown = output.newest;
        *frame = output.frame[output.shown];
    }
    output.unseen = 0;
    SDL_UnlockMutex(output.lock);
    return taken;
}

static uint32_t halvings(uint32_t size)
{
    uint32_t count = 0;

    while (size >>= 1)
        count++;
    return count;
}

static void publish(Surface *surface)
{
    const uint32_t width = surface->width * surfaces_scale();
    const uint32_t height = surface->height * surfaces_scale();
    const SDL_GPUTextureCreateInfo info = {
        .type = SDL_GPU_TEXTURETYPE_2D, .format = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM,
        .usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET,
        .width = width, .height = height, .layer_count_or_depth = 1,
        .num_levels = 1 + halvings(surfaces_scale())
    };
    const SDL_GPUTextureLocation source = { .texture = surface_picture(surface) };
    SDL_GPUTextureLocation target = { 0 };
    SDL_GPUCopyPass *pass;
    GpuFrame *frame;
    int next = 0;

    SDL_LockMutex(output.lock);
    while (next == output.newest || next == output.shown)
        next++;
    SDL_UnlockMutex(output.lock);
    frame = &output.frame[next];
    if (!frame->texture || frame->width != width || frame->height != height) {
        if (frame->texture)
            SDL_ReleaseGPUTexture(device, frame->texture);
        *frame = (GpuFrame){ SDL_CreateGPUTexture(device, &info), width, height, info.num_levels };
    }
    target.texture = frame->texture;
    commands_end_pass();
    pass = SDL_BeginGPUCopyPass(commands_buffer());
    SDL_CopyGPUTextureToTexture(pass, &source, &target, width, height, 1, false);
    SDL_EndGPUCopyPass(pass);
    if (frame->levels > 1)
        SDL_GenerateMipmapsForGPUTexture(commands_buffer(), frame->texture);
    commands_flush();

    SDL_LockMutex(output.lock);
    output.newest = next;
    output.unseen = 1;
    SDL_UnlockMutex(output.lock);
    if (output.on_frame)
        output.on_frame();
}

static struct {
    SDL_Mutex *lock;
    GpuPicture wanted;
} picture = { .wanted = { 1, 1, 1, 1.0f } };

void gpu_set_picture(const GpuPicture *wanted)
{
    SDL_LockMutex(picture.lock);
    picture.wanted = *wanted;
    SDL_UnlockMutex(picture.lock);
}

static void change_picture(void)
{
    GpuPicture wanted;

    SDL_LockMutex(picture.lock);
    wanted = picture.wanted;
    SDL_UnlockMutex(picture.lock);
    surfaces_change((uint32_t)wanted.scale, (uint32_t)wanted.samples);
    textures_set_anisotropy((uint32_t)wanted.anisotropy);
    texture_packs_set(wanted.texture_packs, wanted.write_textures);
    effects_set(wanted.sharpen, wanted.bloom, wanted.colors);
    wide_set_squeeze(wanted.squeeze);
}

static void present(uint32_t address, uint32_t pitch)
{
    const uint32_t *reg = nv2a_registers();
    uint32_t vertical = REG(SET_SURFACE_CLIP_VERTICAL);
    Surface *surface = surface_at(address, pitch, (vertical & 0xFFFF) + (vertical >> 16));
    char path[sizeof screenshot_path];
    const uint64_t start = timing_start();

    if (batch_list) {
        fclose(batch_list);
        batch_list = NULL;
    }
    if (surface) {
        surface_refresh(surface);
        SDL_LockMutex(output.lock);
        SDL_strlcpy(path, screenshot_path, sizeof path);
        screenshot_path[0] = 0;
        SDL_UnlockMutex(output.lock);
        if (path[0]) {
            save_surface(surface, path);
            save_all_surfaces();
            if (getenv("FE_GPU_BATCHES"))
                batch_list = fopen(getenv("FE_GPU_BATCHES"), "w");
        }
        publish(surface);
    } else {
        commands_flush();
    }
    textures_next_frame();
    texture_packs_next_frame();
    memset(&effects_frame, 0, sizeof effects_frame);
    surfaces_next_frame();
    change_picture();
    timing_moment(MOMENT_DRAWN, start);
    timing_frame();
}

/* Start ------------------------------------------------------------------- */

SDL_GPUDevice *gpu_device(void)
{
    return device;
}

int gpu_works(const char *driver)
{
    return SDL_GPUSupportsShaderFormats(shader_formats(), driver);
}

int gpu_start(const char *driver)
{
    static const Nv2aRawBackend backend = {
        .clear = clear, .batch = draw_batch, .copy = copy_pixels, .copied = copied,
        .present = present
    };

    const bool debug = getenv("FE_GPU_DEBUG") != NULL;

    /* Vulkan first: Microsoft's shader compiler is slow enough to be seen as a
     * stutter when something new appears. */
    if (!driver)
        device = SDL_CreateGPUDevice(shader_formats(), debug, "vulkan");
    if (!device)
        device = SDL_CreateGPUDevice(shader_formats(), debug, driver);
    if (!device) {
        fprintf(stderr, "[GPU] %s\n", SDL_GetError());
        return 0;
    }
    output.lock = SDL_CreateMutex();
    picture.lock = SDL_CreateMutex();
    known_start(device);
    commands_start(device);
    textures_start(device);
    surfaces_start(device);
    nv2a_raw_backend_register(&backend);
    fprintf(stderr, "[GPU] drawing with %s, %s\n", SDL_GetGPUDeviceDriver(device),
            SDL_GetStringProperty(SDL_GetGPUDeviceProperties(device),
                                  SDL_PROP_GPU_DEVICE_NAME_STRING, "unknown card"));
    return 1;
}

void gpu_prepare(const char *user_folder, const char *game_folder, void (*names_read)(void))
{
    known_prepare(user_folder);
    texture_packs_start(device, game_folder, user_folder, names_read);
}
