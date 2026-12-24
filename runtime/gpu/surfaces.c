#include "surfaces.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "commands.h"
#include "guest.h"
#include "hash.h"
#include "known_shaders.h"
#include "nv2a.h"
#include "pipelines.h"
#include "shader_compiler.h"
#include "timing.h"
#include "wide.h"

extern uint32_t nv2a_resolve(uint32_t offset);

enum { SURFACES = 32, KEEP_SAMPLES = 120 /* frames */ };

static const SDL_GPUTextureFormat color_format = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
static SDL_GPUTextureFormat depth_format;
static SDL_GPUDevice *device;
static uint32_t scale = 1;
static SDL_GPUSampleCount sample_count = SDL_GPU_SAMPLECOUNT_1;
static Surface surfaces[SURFACES];
static uint32_t frame = 1;
static int resolve_in_pass;

void surfaces_start(SDL_GPUDevice *gpu)
{
    device = gpu;
#ifdef __ANDROID__
    resolve_in_pass = 1;
#else
    resolve_in_pass = getenv("FE_GPU_RESOLVE_IN_PASS") != NULL;
#endif
    /* The game's own format first: its depth bias counts in steps of it. */
    depth_format = SDL_GPUTextureSupportsFormat(gpu, SDL_GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT,
                                                SDL_GPU_TEXTURETYPE_2D,
                                                SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET)
                   ? SDL_GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT
                   : SDL_GPU_TEXTUREFORMAT_D32_FLOAT_S8_UINT;
}

static SDL_GPUSampleCount supported(uint32_t samples)
{
    SDL_GPUSampleCount count = samples >= 8 ? SDL_GPU_SAMPLECOUNT_8
                             : samples >= 4 ? SDL_GPU_SAMPLECOUNT_4
                             : samples >= 2 ? SDL_GPU_SAMPLECOUNT_2 : SDL_GPU_SAMPLECOUNT_1;

    while (count > SDL_GPU_SAMPLECOUNT_1
           && !(SDL_GPUTextureSupportsSampleCount(device, color_format, count)
                && SDL_GPUTextureSupportsSampleCount(device, depth_format, count)))
        count--;
    return count;
}

uint32_t surfaces_scale(void)
{
    return scale;
}

SDL_GPUSampleCount surfaces_samples(void)
{
    return sample_count;
}

SDL_GPUTextureFormat surfaces_depth_format(void)
{
    return depth_format;
}

typedef enum { PICTURE, DEPTH, SAMPLES } Kind;

static SDL_GPUTexture *create(uint32_t width, uint32_t height, Kind kind)
{
    const SDL_GPUTextureCreateInfo info = {
        .type = SDL_GPU_TEXTURETYPE_2D,
        .format = kind == DEPTH ? depth_format : color_format,
        .usage = kind == DEPTH ? SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET
               : kind == SAMPLES ? SDL_GPU_TEXTUREUSAGE_COLOR_TARGET
                                 : SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER,
        .width = width, .height = height, .layer_count_or_depth = 1, .num_levels = 1,
        .sample_count = kind == PICTURE ? SDL_GPU_SAMPLECOUNT_1 : sample_count
    };
    SDL_GPUTexture *texture = SDL_CreateGPUTexture(device, &info);

    if (!texture) {
        fprintf(stderr, "[GPU] no surface of %ux%u: %s\n", width, height, SDL_GetError());
        abort();
    }
    return texture;
}

static void blit(SDL_GPUTexture *from, SDL_GPUBlitRegion source, SDL_GPUTexture *to,
                 SDL_GPUBlitRegion target)
{
    SDL_GPUBlitInfo info = {
        .source = source, .destination = target, .load_op = SDL_GPU_LOADOP_LOAD,
        .filter = SDL_GPU_FILTER_LINEAR
    };

    info.source.texture = from;
    info.destination.texture = to;
    commands_end_pass();
    SDL_BlitGPUTexture(commands_buffer(), &info);
}

/* One triangle that covers the whole target. */
static SDL_GPUShader *all_of_it(void)
{
    static SDL_GPUShader *vertex;

    if (!vertex)
        vertex = shader_compile(device, SDL_GPU_SHADERSTAGE_VERTEX,
            "#version 450\n"
            "void main() {\n"
            "    gl_Position = vec4(gl_VertexIndex == 1 ? 3.0 : -1.0,\n"
            "                       gl_VertexIndex == 2 ? 3.0 : -1.0, 0.0, 1.0);\n"
            "}\n", 0, 0);
    return vertex;
}

#ifdef __ANDROID__
/* Adreno's driver leaves out a pass without a draw, and with it the picture it should make of the samples. This
 * one writes no colour. */
static void draw_nothing(SDL_GPURenderPass *pass)
{
    static SDL_GPUShader *pixel;
    PipelineState state;

    if (!pixel)
        pixel = shader_compile(device, SDL_GPU_SHADERSTAGE_FRAGMENT,
            "#version 450\n"
            "layout(location = 0) out vec4 result;\n"
            "void main() { result = vec4(0.0); }\n", 0, 0);
    if (!all_of_it() || !pixel)
        return;
    memset(&state, 0, sizeof state);
    state.vertex = all_of_it();
    state.pixel = pixel;
    state.primitive = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    state.samples = sample_count;
    SDL_BindGPUGraphicsPipeline(pass, known_pipeline(&state));
    SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
}
#endif

/* Every sample gets the colour its pixel has in the picture. */
static void fill_samples(Surface *surface)
{
    static SDL_GPUShader *pixel;
    static SDL_GPUSampler *sampler;
    const SDL_GPUSamplerCreateInfo nearest = { .min_filter = SDL_GPU_FILTER_NEAREST };
    const SDL_GPUColorTargetInfo target = {
        .texture = surface->samples, .load_op = SDL_GPU_LOADOP_DONT_CARE,
        .store_op = SDL_GPU_STOREOP_STORE
    };
    PipelineState state;
    SDL_GPURenderPass *pass;

    if (!pixel) {
        pixel = shader_compile(device, SDL_GPU_SHADERSTAGE_FRAGMENT,
            "#version 450\n"
            "layout(set = 2, binding = 0) uniform sampler2D picture;\n"
            "layout(location = 0) out vec4 result;\n"
            "void main() { result = texelFetch(picture, ivec2(gl_FragCoord.xy), 0); }\n", 1, 0);
        sampler = SDL_CreateGPUSampler(device, &nearest);
    }
    if (!all_of_it() || !pixel)
        return;
    memset(&state, 0, sizeof state);
    state.vertex = all_of_it();
    state.pixel = pixel;
    state.primitive = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    state.color_mask = 0xF;
    state.samples = sample_count;
    commands_end_pass();
    pass = SDL_BeginGPURenderPass(commands_buffer(), &target, 1, NULL);
    SDL_BindGPUGraphicsPipeline(pass, known_pipeline(&state));
    SDL_BindGPUFragmentSamplers(pass, 0,
        &(SDL_GPUTextureSamplerBinding){ surface->picture, sampler }, 1);
    SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
    SDL_EndGPURenderPass(pass);
}

SDL_GPUTexture *surface_target(Surface *surface, int keep)
{
    if (surface->depth || sample_count == SDL_GPU_SAMPLECOUNT_1)
        return surface->picture;
    if (!surface->samples) {
        surface->samples = create(surface->width * scale, surface->height * scale, SAMPLES);
        surface->state = PICTURE_NEWER;
    }
    if (surface->state == PICTURE_NEWER && keep)
        fill_samples(surface);
    surface->state = SAMPLES_NEWER;
    return surface->samples;
}

SDL_GPUTexture *surface_resolved(const Surface *surface)
{
    return resolve_in_pass && surface->samples ? surface->picture : NULL;
}

void surface_was_drawn(Surface *surface, int with_draw)
{
    surface->resolves = with_draw && surface_resolved(surface) != NULL;
}

SDL_GPUTexture *surface_picture(Surface *surface)
{
    if (surface->state == SAMPLES_NEWER && surface->resolves) {
        commands_end_pass();
        surface->state = SAME;
    } else if (surface->state == SAMPLES_NEWER) {
        const SDL_GPUColorTargetInfo target = {
            .texture = surface->samples, .load_op = SDL_GPU_LOADOP_LOAD,
            .store_op = SDL_GPU_STOREOP_RESOLVE_AND_STORE, .resolve_texture = surface->picture
        };

        SDL_GPURenderPass *pass;

        commands_end_pass();
        pass = SDL_BeginGPURenderPass(commands_buffer(), &target, 1, NULL);
#ifdef __ANDROID__
        draw_nothing(pass);
#endif
        SDL_EndGPURenderPass(pass);
        surface->state = SAME;
    }
    return surface->picture;
}

SDL_GPUTexture *surface_picture_to_change(Surface *surface)
{
    surface_picture(surface);
    surface->state = surface->samples ? PICTURE_NEWER : SAME;
    return surface->picture;
}

static void release_samples(Surface *surface)
{
    surface_picture(surface);
    SDL_ReleaseGPUTexture(device, surface->samples);
    surface->samples = NULL;
    surface->state = SAME;
    surface->resolves = 0;
}

static void clear_new_depth(const Surface *surface)
{
    const SDL_GPUDepthStencilTargetInfo target = {
        .texture = surface->picture, .clear_depth = 1.0f,
        .load_op = SDL_GPU_LOADOP_CLEAR, .store_op = SDL_GPU_STOREOP_STORE,
        .stencil_load_op = SDL_GPU_LOADOP_CLEAR, .stencil_store_op = SDL_GPU_STOREOP_STORE
    };

    commands_end_pass();
    SDL_EndGPURenderPass(SDL_BeginGPURenderPass(commands_buffer(), NULL, 0, &target));
}

/* The card does not know of an upload before commands_flush(). */
static void release_upload(Surface *surface)
{
    if (!surface->upload)
        return;
    if (surface->uploaded == commands_number())
        commands_flush();
    SDL_ReleaseGPUTexture(device, surface->upload);
    surface->upload = NULL;
}

static void release(Surface *surface)
{
    release_upload(surface);
    SDL_ReleaseGPUTexture(device, surface->picture);
    SDL_ReleaseGPUTexture(device, surface->samples);
    memset(surface, 0, sizeof *surface);
}

static Surface *free_place(void)
{
    Surface *oldest = &surfaces[0];

    for (int i = 0; i < SURFACES; i++) {
        if (!surfaces[i].picture)
            return &surfaces[i];
        if (surfaces[i].used < oldest->used)
            oldest = &surfaces[i];
    }
    release(oldest);
    return oldest;
}

void surfaces_change(uint32_t new_scale, uint32_t samples)
{
    const SDL_GPUSampleCount new_count = supported(samples);
    const uint32_t old_scale = scale;

    if (new_scale == scale && new_count == sample_count)
        return;
    for (int i = 0; i < SURFACES; i++)
        if (surfaces[i].picture)
            release_samples(&surfaces[i]);
    scale = new_scale;
    sample_count = new_count;
    for (int i = 0; i < SURFACES; i++) {
        Surface *surface = &surfaces[i];
        const uint32_t width = surface->width, height = surface->height;
        SDL_GPUTexture *old = surface->picture;

        if (!old || (scale == old_scale && !surface->depth))
            continue;
        surface->picture = create(width * scale, height * scale, surface->depth ? DEPTH : PICTURE);
        if (surface->depth)
            clear_new_depth(surface);
        else
            blit(old, (SDL_GPUBlitRegion){ .w = width * old_scale, .h = height * old_scale },
                 surface->picture, (SDL_GPUBlitRegion){ .w = width * scale, .h = height * scale });
        SDL_ReleaseGPUTexture(device, old);
    }
}

static void grow(Surface *surface, uint32_t height)
{
    SDL_GPUTexture *old = surface_picture(surface);
    const SDL_GPUBlitRegion all = { .w = surface->width * scale, .h = surface->height * scale };

    release_samples(surface);
    surface->picture = create(surface->width * scale, height * scale,
                              surface->depth ? DEPTH : PICTURE);
    surface->height = height;
    if (surface->depth) {
        clear_new_depth(surface);
    } else {
        blit(old, all, surface->picture, all);
        surface->checked = 0;
        release_upload(surface);
    }
    SDL_ReleaseGPUTexture(device, old);
}

static Surface *find_or_create(const Surface *wanted)
{
    Surface *surface;

    for (int i = 0; i < SURFACES; i++) {
        surface = &surfaces[i];
        if (!surface->picture || surface->address != wanted->address
            || surface->depth != wanted->depth)
            continue;
        if (surface->pitch != wanted->pitch || surface->bytes != wanted->bytes
            || surface->swizzled != wanted->swizzled || surface->width != wanted->width) {
            release(surface);
            break;
        }
        if (surface->height < wanted->height)
            grow(surface, wanted->height);
        surface->used = frame;
        return surface;
    }
    surface = free_place();
    *surface = *wanted;
    surface->picture = create(surface->width * scale, surface->height * scale,
                              surface->depth ? DEPTH : PICTURE);
    surface->used = frame;
    if (surface->depth)
        clear_new_depth(surface);
    return surface;
}

static int read_shape(Surface *wanted, const uint32_t *reg)
{
    static int told;
    uint32_t format = REG(SET_SURFACE_FORMAT), vertical = REG(SET_SURFACE_CLIP_VERTICAL);

    /* D3D clears a swizzled texture as a linear one. The size in the format,
     * which only swizzled ones have, gives it away. */
    wanted->swizzled = (format >> 8 & 0xF) == 2
                       || (format >> 16 && (wanted->bytes << (format >> 16 & 0xF)) == wanted->pitch);
    if (wanted->swizzled) {
        wanted->width = 1u << (format >> 16 & 0xF);
        wanted->height = 1u << (format >> 24 & 0xF);
    } else {
        if (!wanted->bytes)
            return 0;
        wanted->width = wanted->pitch / wanted->bytes;
        wanted->height = (vertical & 0xFFFF) + (vertical >> 16);
    }
    if (format >> 12 & 0xF && !told++)
        fprintf(stderr, "[GPU] anti-aliased surfaces are not supported\n");
    return wanted->width && wanted->height && wanted->width <= 4096 && wanted->height <= 4096;
}

Surface *surface_color(const uint32_t *reg)
{
    static const uint8_t bytes[16] = { 0, 2, 2, 2, 4, 4, 4, 4, 4, 1, 2 };
    Surface wanted = {
        .address = nv2a_resolve(REG(SET_SURFACE_COLOR_OFFSET)),
        .pitch = REG(SET_SURFACE_PITCH) & 0xFFFF,
        .bytes = bytes[REG(SET_SURFACE_FORMAT) & 0xF]
    };

    if (!REG(SET_SURFACE_COLOR_OFFSET) || !read_shape(&wanted, reg))
        return NULL;
    return find_or_create(&wanted);
}

Surface *surface_depth(const uint32_t *reg)
{
    Surface wanted = {
        .address = nv2a_resolve(REG(SET_SURFACE_ZETA_OFFSET)),
        .pitch = REG(SET_SURFACE_PITCH) >> 16,
        .bytes = (REG(SET_SURFACE_FORMAT) >> 4 & 0xF) == 1 ? 2 : 4,
        .depth = 1
    };

    if (!REG(SET_SURFACE_ZETA_OFFSET) || !wanted.pitch || !read_shape(&wanted, reg))
        return NULL;
    return find_or_create(&wanted);
}

Surface *surface_at(uint32_t address, uint32_t pitch, uint32_t height)
{
    Surface wanted = { .address = address, .pitch = pitch, .height = height };

    for (int i = 0; i < SURFACES; i++) {
        Surface *surface = &surfaces[i];

        if (surface->picture && !surface->depth && !surface->swizzled
            && address >= surface->address
            && address < surface->address + surface->pitch * surface->height
            && (!pitch || (pitch == surface->pitch && address == surface->address)))
            return surface;
    }
    if (!pitch || !height)
        return NULL;
    wanted.bytes = pitch < 2 * 1024 ? 2 : 4;
    wanted.width = pitch / wanted.bytes;
    return find_or_create(&wanted);
}

Surface *surface_behind(const Texture *texture)
{
    int linear = texture_is_linear(texture->format);

    for (int i = 0; i < SURFACES; i++) {
        Surface *surface = &surfaces[i];

        if (!surface->picture || surface->address != texture->address || !surface->drawn)
            continue;
        if (surface->depth) {
            static int told;

            if (!told++)
                fprintf(stderr, "[GPU] a depth buffer used as a texture is not supported\n");
            continue;
        }
        if (surface->bytes != texture_texel_bytes(texture->format))
            continue;
        if (linear ? !surface->swizzled && surface->pitch == texture->pitch
                         && texture->height <= surface->height
                   : surface->swizzled && surface->width == texture->width
                         && surface->height == texture->height)
            return surface;
    }
    return NULL;
}

static const uint8_t *memory_behind(const Surface *surface, uint32_t *size)
{
    *size = surface->pitch * surface->height;
    if (surface->swizzled)
        *size = surface->width * surface->height * surface->bytes;
    return guest_memory(surface->address, *size);
}

/* Where what the game wrote itself goes on the card. On a wide screen films and
 * such keep their shape, between black sides. */
static SDL_GPUBlitRegion written_area(Surface *surface, uint32_t x, uint32_t y, uint32_t width,
                                      uint32_t height)
{
    const float squeeze = surface->width == 640 && !surface->swizzled ? wide_squeeze() : 1.0f;
    const uint32_t margin = (uint32_t)((float)(surface->width * scale) * (1.0f - squeeze) / 2.0f);

    if (squeeze != 1.0f && width == surface->width) {
        const SDL_GPUColorTargetInfo black = {
            .texture = surface_picture_to_change(surface), .clear_color = { 0, 0, 0, 1 },
            .load_op = SDL_GPU_LOADOP_CLEAR, .store_op = SDL_GPU_STOREOP_STORE
        };

        commands_end_pass();
        SDL_EndGPURenderPass(SDL_BeginGPURenderPass(commands_buffer(), &black, 1, NULL));
    }
    return (SDL_GPUBlitRegion){
        .x = margin + (uint32_t)((float)(x * scale) * squeeze), .y = y * scale,
        .w = (uint32_t)((float)(width * scale) * squeeze), .h = height * scale
    };
}

void surface_written(Surface *surface, uint32_t x, uint32_t y, uint32_t width, uint32_t height)
{
    Texture texture = {
        .format = surface->bytes == 4 ? TEXTURE_FORMAT_LIN_A8R8G8B8 : 0x11,
        .width = width, .height = height, .pitch = surface->pitch
    };
    SDL_GPUTextureRegion region = { .x = x, .y = y, .w = width, .h = height, .d = 1 };
    const SDL_GPUBlitRegion source = { .x = x, .y = y, .w = width, .h = height };
    uint32_t size;
    const uint8_t *data = memory_behind(surface, &size);
    uint64_t hash;
    uint32_t *room;

    if (!data || surface->bytes == 1)
        return;
    if (surface->swizzled)
        texture.format = surface->bytes == 4 ? TEXTURE_FORMAT_A8R8G8B8 : 0x05;
    if (!surface->upload)
        surface->upload = create(surface->width, surface->height, PICTURE);
    else if (surface->uploaded == commands_number())
        commands_flush();
    region.texture = surface->upload;
    room = commands_upload(&region, width * height * 4, width);
    if (!room)
        return;
    texture_decode(&texture, data + y * surface->pitch + x * surface->bytes, room);
    surface->uploaded = commands_number();
    blit(surface->upload, source, surface_picture_to_change(surface),
         written_area(surface, x, y, width, height));
    hash = hash_bytes(data, size, 0);
    if (hash != surface->hash)
        timing_moment(MOMENT_FILM, timing_start());
    surface->hash = hash;
    surface->checked = frame;
}

void surface_refresh(Surface *surface)
{
    uint32_t size;
    const uint8_t *data;

    if (surface->checked == frame || surface->depth)
        return;
    data = memory_behind(surface, &size);
    if (!data)
        return;
    if (!surface->checked || surface->hash != hash_bytes(data, size, 0))
        surface_written(surface, 0, 0, surface->width, surface->height);
    surface->checked = frame;
}

SDL_GPUTexture *surface_copy(Surface *surface)
{
    static SDL_GPUTexture *copy;
    static uint32_t width, height;      /* on the card */
    const SDL_GPUTextureLocation source = { .texture = surface->picture };
    SDL_GPUTextureLocation target = { 0 };
    SDL_GPUCopyPass *pass;

    if (sample_count != SDL_GPU_SAMPLECOUNT_1)
        return surface_picture(surface);
    if (!copy || width != surface->width * scale || height != surface->height * scale) {
        if (copy)
            SDL_ReleaseGPUTexture(device, copy);
        width = surface->width * scale;
        height = surface->height * scale;
        copy = create(width, height, PICTURE);
    }
    target.texture = copy;
    commands_end_pass();
    pass = SDL_BeginGPUCopyPass(commands_buffer());
    SDL_CopyGPUTextureToTexture(pass, &source, &target, width, height, 1, true);
    SDL_EndGPUCopyPass(pass);
    return copy;
}

uint32_t *surface_read(Surface *surface, uint32_t times)
{
    const uint32_t width = surface->width * times, height = surface->height * times;
    const uint32_t size = width * height * 4;
    const SDL_GPUTransferBufferCreateInfo info = {
        .usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, .size = size
    };
    SDL_GPUTransferBuffer *transfer = SDL_CreateGPUTransferBuffer(device, &info);
    SDL_GPUTexture *copy = create(width, height, PICTURE);
    const SDL_GPUBlitRegion source = { .w = surface->width * scale, .h = surface->height * scale };
    const SDL_GPUBlitRegion target = { .w = width, .h = height };
    const SDL_GPUTextureRegion region = { .texture = copy, .w = width, .h = height, .d = 1 };
    const SDL_GPUTextureTransferInfo to = { .transfer_buffer = transfer };
    uint32_t *pixels = malloc(size);
    const void *mapped;
    const uint64_t start = timing_start();
    SDL_GPUCopyPass *pass;

    if (!transfer || !pixels) {
        free(pixels);
        return NULL;
    }
    blit(surface_picture(surface), source, copy, target);
    pass = SDL_BeginGPUCopyPass(commands_buffer());
    SDL_DownloadFromGPUTexture(pass, &region, &to);
    SDL_EndGPUCopyPass(pass);
    commands_finish();
    mapped = SDL_MapGPUTransferBuffer(device, transfer, false);
    if (mapped)
        memcpy(pixels, mapped, size);
    SDL_UnmapGPUTransferBuffer(device, transfer);
    SDL_ReleaseGPUTransferBuffer(device, transfer);
    SDL_ReleaseGPUTexture(device, copy);
    timing_end(TIME_READING, start);
    return pixels;
}

Surface *surface_number(int number)
{
    return surfaces[number].picture && !surfaces[number].depth ? &surfaces[number] : NULL;
}

int surfaces_count(void)
{
    return SURFACES;
}

void surfaces_next_frame(void)
{
    frame++;
    for (int i = 0; i < SURFACES; i++)
        if (surfaces[i].samples && surfaces[i].used + KEEP_SAMPLES < frame)
            release_samples(&surfaces[i]);
}
