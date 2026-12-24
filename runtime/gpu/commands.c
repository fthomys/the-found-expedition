#include "commands.h"
#include "timing.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    VERTEX_BYTES = 16 << 20,
    INDEX_BYTES = 4 << 20,
    PICTURE_BYTES = 16 << 20,
    UPLOADS = 1024,
    MIPMAPS = 256,
    SETS = 6
};

typedef struct {
    SDL_GPUTextureTransferInfo source;
    SDL_GPUTextureRegion target;
} Upload;

/* The memory of one batch of commands, reused when the card is done with it. */
typedef struct {
    SDL_GPUTransferBuffer *transfer;    /* vertices, then indices, then pictures */
    SDL_GPUBuffer *vertices, *indices;
    SDL_GPUFence *fence;
} Set;

static SDL_GPUDevice *device;
static Set sets[SETS];
static Set *set;
static uint8_t *memory;
static uint32_t vertices_used, indices_used, pictures_used;
static Upload uploads[UPLOADS];
static uint32_t upload_count;
static SDL_GPUTexture *mipmaps[MIPMAPS];
static uint32_t mipmap_count;
static SDL_GPUCommandBuffer *buffer;
static SDL_GPURenderPass *pass;
static Targets pass_targets;
static uint32_t number, pass_number;

static void fail(const char *what)
{
    fprintf(stderr, "[GPU] %s: %s\n", what, SDL_GetError());
    abort();
}

void commands_start(SDL_GPUDevice *gpu)
{
    device = gpu;
}

static void create_set(Set *new_set)
{
    const SDL_GPUTransferBufferCreateInfo transfer = {
        .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,
        .size = VERTEX_BYTES + INDEX_BYTES + PICTURE_BYTES
    };
    const SDL_GPUBufferCreateInfo vertices = { SDL_GPU_BUFFERUSAGE_VERTEX, VERTEX_BYTES, 0 };
    const SDL_GPUBufferCreateInfo indices = { SDL_GPU_BUFFERUSAGE_INDEX, INDEX_BYTES, 0 };

    new_set->transfer = SDL_CreateGPUTransferBuffer(device, &transfer);
    new_set->vertices = SDL_CreateGPUBuffer(device, &vertices);
    new_set->indices = SDL_CreateGPUBuffer(device, &indices);
    if (!new_set->transfer || !new_set->vertices || !new_set->indices)
        fail("no memory for drawing");
}

static void begin(void)
{
    static int next;

    set = &sets[next];
    next = (next + 1) % SETS;
    if (!set->transfer)
        create_set(set);
    if (set->fence) {
        const uint64_t start = timing_start();

        SDL_WaitForGPUFences(device, true, &set->fence, 1);
        timing_end(TIME_WAITING, start);
        SDL_ReleaseGPUFence(device, set->fence);
        set->fence = NULL;
    }
    memory = SDL_MapGPUTransferBuffer(device, set->transfer, false);
    buffer = SDL_AcquireGPUCommandBuffer(device);
    if (!memory || !buffer)
        fail("cannot record commands");
    vertices_used = indices_used = pictures_used = upload_count = mipmap_count = 0;
    number++;
}

SDL_GPUCommandBuffer *commands_buffer(void)
{
    if (!buffer)
        begin();
    return buffer;
}

uint32_t commands_number(void)
{
    commands_buffer();
    return number;
}

static void copy_buffer(SDL_GPUCopyPass *copies, uint32_t from, SDL_GPUBuffer *to, uint32_t size)
{
    const SDL_GPUTransferBufferLocation source = { set->transfer, from };
    const SDL_GPUBufferRegion target = { to, 0, size };

    if (size)
        SDL_UploadToGPUBuffer(copies, &source, &target, false);
}

void commands_flush(void)
{
    if (!buffer)
        return;
    commands_end_pass();
    SDL_UnmapGPUTransferBuffer(device, set->transfer);
    if (vertices_used || indices_used || upload_count || mipmap_count) {
        SDL_GPUCommandBuffer *before = SDL_AcquireGPUCommandBuffer(device);
        SDL_GPUCopyPass *copies;

        if (!before)
            fail("cannot record uploads");
        copies = SDL_BeginGPUCopyPass(before);
        copy_buffer(copies, 0, set->vertices, vertices_used);
        copy_buffer(copies, VERTEX_BYTES, set->indices, indices_used);
        for (uint32_t i = 0; i < upload_count; i++)
            SDL_UploadToGPUTexture(copies, &uploads[i].source, &uploads[i].target, false);
        SDL_EndGPUCopyPass(copies);
        for (uint32_t i = 0; i < mipmap_count; i++)
            SDL_GenerateMipmapsForGPUTexture(before, mipmaps[i]);
        SDL_SubmitGPUCommandBuffer(before);
    }
    set->fence = SDL_SubmitGPUCommandBufferAndAcquireFence(buffer);
    if (!set->fence)
        fail("the graphics card rejected the commands");
    buffer = NULL;
}

void commands_finish(void)
{
    commands_flush();
    if (set && set->fence)
        SDL_WaitForGPUFences(device, true, &set->fence, 1);
}

int commands_reserve(uint32_t vertex_bytes, uint32_t index_bytes)
{
    if (vertex_bytes > VERTEX_BYTES - 16 || index_bytes > INDEX_BYTES - 16) {
        fprintf(stderr, "[GPU] a draw with %u bytes of vertices and %u of indices is too large\n",
                vertex_bytes, index_bytes);
        return 0;
    }
    commands_buffer();
    if (vertices_used + vertex_bytes + 16 > VERTEX_BYTES
        || indices_used + index_bytes + 16 > INDEX_BYTES) {
        commands_flush();
        commands_buffer();
    }
    return 1;
}

static void *take(uint32_t start, uint32_t *used, uint32_t size, uint32_t *offset)
{
    *offset = *used;
    *used += (size + 15) & ~15u;
    return memory + start + *offset;
}

void *commands_vertex_room(uint32_t size, uint32_t *offset)
{
    return take(0, &vertices_used, size, offset);
}

void *commands_index_room(uint32_t size, uint32_t *offset)
{
    return take(VERTEX_BYTES, &indices_used, size, offset);
}

SDL_GPUBuffer *commands_vertices(void)
{
    return set->vertices;
}

SDL_GPUBuffer *commands_indices(void)
{
    return set->indices;
}

void *commands_upload(const SDL_GPUTextureRegion *region, uint32_t size, uint32_t row_pixels)
{
    const uint32_t start = VERTEX_BYTES + INDEX_BYTES;
    uint32_t offset;
    void *at;

    if (size > PICTURE_BYTES - 16)
        return NULL;
    commands_buffer();
    if (upload_count == UPLOADS || pictures_used + size + 16 > PICTURE_BYTES) {
        commands_flush();
        commands_buffer();
    }
    at = take(start, &pictures_used, size, &offset);
    uploads[upload_count++] = (Upload){
        .source = { set->transfer, start + offset, row_pixels, 0 },
        .target = *region
    };
    return at;
}

void commands_mipmaps(SDL_GPUTexture *texture)
{
    commands_buffer();
    if (mipmap_count == MIPMAPS) {
        commands_flush();
        commands_buffer();
    }
    mipmaps[mipmap_count++] = texture;
}

void commands_end_pass(void)
{
    if (pass)
        SDL_EndGPURenderPass(pass);
    pass = NULL;
}

SDL_GPURenderPass *commands_pass(const Targets *targets)
{
    SDL_GPUColorTargetInfo color = {
        .texture = targets->color, .resolve_texture = targets->resolved,
        .store_op = targets->resolved ? SDL_GPU_STOREOP_RESOLVE_AND_STORE : SDL_GPU_STOREOP_STORE
    };
    SDL_GPUDepthStencilTargetInfo depth = {
        .texture = targets->depth,
        .store_op = SDL_GPU_STOREOP_STORE, .stencil_store_op = SDL_GPU_STOREOP_STORE
    };
    int clears = targets->clear_color || targets->clear_depth || targets->clear_stencil;

    if (pass && !clears && pass_targets.color == targets->color
        && pass_targets.depth == targets->depth)
        return pass;
    commands_end_pass();
    color.load_op = targets->clear_color ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD;
    memcpy(&color.clear_color, targets->color_value, sizeof color.clear_color);
    depth.load_op = targets->clear_depth ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD;
    depth.stencil_load_op = targets->clear_stencil ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD;
    depth.clear_depth = targets->depth_value;
    depth.clear_stencil = targets->stencil_value;
    pass = SDL_BeginGPURenderPass(commands_buffer(), &color, 1, targets->depth ? &depth : NULL);
    if (!pass)
        fail("cannot begin drawing");
    pass_targets = *targets;
    pass_number++;
    return pass;
}

uint32_t commands_pass_number(void)
{
    return pass_number;
}
