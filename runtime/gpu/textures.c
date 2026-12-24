#include "textures.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "commands.h"
#include "guest.h"
#include "hash.h"
#include "nv2a.h"
#include "texture_packs.h"
#include "timing.h"

extern uint32_t nv2a_resolve(uint32_t offset);

typedef enum { LAYOUT_NONE, LAYOUT_SWIZZLED, LAYOUT_LINEAR, LAYOUT_BLOCKS } Layout;

typedef struct {
    Layout layout;
    uint8_t bytes;              /* per texel, or per block of 4x4 */
    uint8_t twin;               /* the linear format with the same texels */
    uint8_t opaque;
} Format;

static const Format formats[0x42] = {
    [0x00] = { LAYOUT_SWIZZLED, 1, 0x13, 1 },   /* L8 */
    [0x01] = { LAYOUT_SWIZZLED, 1, 0x1B, 0 },   /* AY8 */
    [0x02] = { LAYOUT_SWIZZLED, 2, 0x10, 0 },   /* A1R5G5B5 */
    [0x03] = { LAYOUT_SWIZZLED, 2, 0x1C, 1 },   /* X1R5G5B5 */
    [0x04] = { LAYOUT_SWIZZLED, 2, 0x1D, 0 },   /* A4R4G4B4 */
    [0x05] = { LAYOUT_SWIZZLED, 2, 0x11, 1 },   /* R5G6B5 */
    [0x06] = { LAYOUT_SWIZZLED, 4, 0x12, 0 },   /* A8R8G8B8 */
    [0x07] = { LAYOUT_SWIZZLED, 4, 0x1E, 1 },   /* X8R8G8B8 */
    [0x0B] = { LAYOUT_SWIZZLED, 1, 0x0B, 0 },   /* P8 */
    [0x0C] = { LAYOUT_BLOCKS, 8, 0x0C, 0 },     /* DXT1 */
    [0x0E] = { LAYOUT_BLOCKS, 16, 0x0E, 0 },    /* DXT3 */
    [0x0F] = { LAYOUT_BLOCKS, 16, 0x0F, 0 },    /* DXT5 */
    [0x10] = { LAYOUT_LINEAR, 2, 0x10, 0 },
    [0x11] = { LAYOUT_LINEAR, 2, 0x11, 1 },
    [0x12] = { LAYOUT_LINEAR, 4, 0x12, 0 },
    [0x13] = { LAYOUT_LINEAR, 1, 0x13, 1 },
    [0x19] = { LAYOUT_SWIZZLED, 1, 0x1F, 0 },   /* A8 */
    [0x1A] = { LAYOUT_SWIZZLED, 2, 0x20, 0 },   /* A8L8 */
    [0x1B] = { LAYOUT_LINEAR, 1, 0x1B, 0 },
    [0x1C] = { LAYOUT_LINEAR, 2, 0x1C, 1 },
    [0x1D] = { LAYOUT_LINEAR, 2, 0x1D, 0 },
    [0x1E] = { LAYOUT_LINEAR, 4, 0x1E, 1 },
    [0x1F] = { LAYOUT_LINEAR, 1, 0x1F, 0 },
    [0x20] = { LAYOUT_LINEAR, 2, 0x20, 0 },
    [0x24] = { LAYOUT_LINEAR, 2, 0x24, 1 },     /* YUY2 */
    [0x25] = { LAYOUT_LINEAR, 2, 0x25, 1 },     /* UYVY */
    [0x3A] = { LAYOUT_SWIZZLED, 4, 0x3F, 0 },   /* A8B8G8R8 */
    [0x3B] = { LAYOUT_SWIZZLED, 4, 0x40, 0 },   /* B8G8R8A8 */
    [0x3C] = { LAYOUT_SWIZZLED, 4, 0x41, 0 },   /* R8G8B8A8 */
    [0x3F] = { LAYOUT_LINEAR, 4, 0x3F, 0 },
    [0x40] = { LAYOUT_LINEAR, 4, 0x40, 0 },
    [0x41] = { LAYOUT_LINEAR, 4, 0x41, 0 },
};

/* A picture on the card for one Texture. */
typedef struct {
    Texture key;
    SDL_GPUTexture *picture;
    uint64_t hash;
    uint32_t checked, used;     /* frames */
    uint32_t drawn;             /* the commands it was last used in */
    uint64_t first;             /* key of its first level for texture_packs.c, 0: none */
    int known;                  /* its number there, or TEXTURE_UNKNOWN, TEXTURE_ASK_AGAIN */
} Entry;

enum { ENTRIES = 2048, KEEP_FRAMES = 600, LEVELS = 12 };

static SDL_GPUDevice *device;
static Entry entries[ENTRIES];
static uint32_t frame = 1;
static uint32_t anisotropy = 1;

static const Format *format_of(uint32_t format)
{
    static const Format none;

    return format < sizeof formats / sizeof formats[0] ? &formats[format] : &none;
}

/* Some phones cannot read DXT blocks: they are decoded before the upload there and take up to eight times the memory. */
static bool blocks_on_card;

void textures_start(SDL_GPUDevice *gpu)
{
    const SDL_GPUTextureFormat formats[] = { SDL_GPU_TEXTUREFORMAT_BC1_RGBA_UNORM, SDL_GPU_TEXTUREFORMAT_BC2_RGBA_UNORM,
                                             SDL_GPU_TEXTUREFORMAT_BC3_RGBA_UNORM };

    device = gpu;
    blocks_on_card = !getenv("FE_GPU_NO_BLOCKS");
    for (size_t i = 0; i < SDL_arraysize(formats); i++)
        blocks_on_card &= SDL_GPUTextureSupportsFormat(gpu, formats[i], SDL_GPU_TEXTURETYPE_2D, SDL_GPU_TEXTUREUSAGE_SAMPLER);
    if (!blocks_on_card)
        fprintf(stderr, "[GPU] this card has no DXT textures, decoding them here\n");
}

int texture_is_linear(uint32_t format)
{
    return format_of(format)->layout == LAYOUT_LINEAR;
}

int texture_is_opaque(uint32_t format)
{
    return format_of(format)->opaque;
}

uint32_t texture_texel_bytes(uint32_t format)
{
    return format_of(format)->bytes;
}

void texture_read(Texture *texture, const uint32_t *reg, int stage)
{
    const uint32_t at = 0x40u * (uint32_t)stage;
    uint32_t format = REG(SET_TEXTURE_FORMAT + at);

    memset(texture, 0, sizeof *texture);
    texture->address = nv2a_resolve(REG(SET_TEXTURE_OFFSET + at));
    texture->format = format >> 8 & 0xFF;
    texture->cube = format >> 2 & 1;
    if (texture_is_linear(texture->format)) {
        uint32_t size = REG(SET_TEXTURE_IMAGE_RECT + at);

        texture->width = size >> 16;
        texture->height = size & 0xFFFF;
        texture->levels = 1;
        texture->pitch = REG(SET_TEXTURE_CONTROL1 + at) >> 16;
    } else {
        texture->levels = format >> 16 & 0xF;
        texture->width = 1u << (format >> 20 & 0xF);
        texture->height = 1u << (format >> 24 & 0xF);
        if ((format >> 4 & 0xF) == 3)
            texture->depth = 1u << (format >> 28 & 0xF);
    }
    if (texture->format == TEXTURE_FORMAT_P8) {
        uint32_t palette = REG(SET_TEXTURE_PALETTE + at);

        texture->palette = nv2a_resolve(palette & ~0x3Fu);
        texture->palette_colors = 256u >> (palette >> 2 & 3);
    }
}

static uint32_t argb(uint32_t a, uint32_t r, uint32_t g, uint32_t b)
{
    return a << 24 | r << 16 | g << 8 | b;
}

static uint32_t widen(uint32_t value, int bits)
{
    value &= (1u << bits) - 1;
    return bits == 4 ? value * 17 : bits == 5 ? value << 3 | value >> 2 : value << 2 | value >> 4;
}

static uint32_t clamp_byte(int value)
{
    return value < 0 ? 0 : value > 255 ? 255 : (uint32_t)value;
}

/* BT.601, two texels share their colour. */
static uint32_t yuv_texel(const uint8_t *row, uint32_t x, int luma_first)
{
    const uint8_t *pair = row + 4 * (x / 2);
    int y = 298 * (pair[2 * (x & 1) + (luma_first ? 0 : 1)] - 16);
    int u = pair[luma_first ? 1 : 0] - 128, v = pair[luma_first ? 3 : 2] - 128;

    return argb(255, clamp_byte((y + 409 * v + 128) >> 8),
                clamp_byte((y - 100 * u - 208 * v + 128) >> 8),
                clamp_byte((y + 516 * u + 128) >> 8));
}

/* Texel `index` of a row or a swizzled picture, in a linear format. */
static uint32_t read_texel(uint32_t format, const uint8_t *data, uint32_t index,
                           const uint32_t *palette, uint32_t palette_mask)
{
    uint32_t value;

    switch (texture_texel_bytes(format)) {
    case 1:  value = data[index]; break;
    case 2:  value = ((const uint16_t *)data)[index]; break;
    default: value = ((const uint32_t *)data)[index]; break;
    }
    switch (format) {
    case TEXTURE_FORMAT_P8: return palette[value & palette_mask];
    case 0x12: return value;
    case 0x1E: return value | 0xFF000000u;
    case 0x3F: return argb(value >> 24, value & 0xFF, value >> 8 & 0xFF, value >> 16 & 0xFF);
    case 0x40: return argb(value & 0xFF, value >> 8 & 0xFF, value >> 16 & 0xFF, value >> 24);
    case 0x41: return value >> 8 | value << 24;
    case 0x10: return argb(value >> 15 ? 255 : 0, widen(value >> 10, 5), widen(value >> 5, 5), widen(value, 5));
    case 0x1C: return argb(255, widen(value >> 10, 5), widen(value >> 5, 5), widen(value, 5));
    case 0x11: return argb(255, widen(value >> 11, 5), widen(value >> 5, 6), widen(value, 5));
    case 0x1D: return argb(widen(value >> 12, 4), widen(value >> 8, 4), widen(value >> 4, 4), widen(value, 4));
    case 0x13: return argb(255, value, value, value);
    case 0x1B: return argb(value, value, value, value);
    case 0x1F: return argb(value, 255, 255, 255);
    case 0x20: return argb(value >> 8, value & 0xFF, value & 0xFF, value & 0xFF);
    case 0x24: return yuv_texel(data, index, 1);
    case 0x25: return yuv_texel(data, index, 0);
    default:   return 0xFFFF00FFu;
    }
}

static uint32_t depth_of(const Texture *texture)
{
    return texture->depth ? texture->depth : 1;
}

/* The bits of a swizzled index that come from x, y and z, taken in turn. */
static void swizzle_masks(uint32_t width, uint32_t height, uint32_t depth, uint32_t *x, uint32_t *y,
                          uint32_t *z)
{
    uint32_t bit = 1;

    *x = *y = *z = 0;
    for (uint32_t size = 1; size < width || size < height || size < depth; size <<= 1) {
        if (size < width) {
            *x |= bit;
            bit <<= 1;
        }
        if (size < height) {
            *y |= bit;
            bit <<= 1;
        }
        if (size < depth) {
            *z |= bit;
            bit <<= 1;
        }
    }
}

static void decode(const Texture *texture, const uint8_t *data, uint32_t width, uint32_t height,
                   uint32_t depth, const uint32_t *palette, uint32_t *out)
{
    const Format *format = format_of(texture->format);

    if (format->layout == LAYOUT_LINEAR) {
        for (uint32_t y = 0; y < height; y++, data += texture->pitch)
            for (uint32_t x = 0; x < width; x++)
                *out++ = read_texel(format->twin, data, x, NULL, 0);
        return;
    }
    uint32_t x_mask, y_mask, z_mask, z_bits = 0;

    swizzle_masks(width, height, depth, &x_mask, &y_mask, &z_mask);
    for (uint32_t z = 0; z < depth; z++) {
        uint32_t y_bits = 0;

        for (uint32_t y = 0; y < height; y++) {
            uint32_t x_bits = 0;

            for (uint32_t x = 0; x < width; x++) {
                *out++ = read_texel(format->twin, data, x_bits | y_bits | z_bits, palette,
                                    texture->palette_colors - 1);
                x_bits = (x_bits - x_mask) & x_mask;
            }
            y_bits = (y_bits - y_mask) & y_mask;
        }
        z_bits = (z_bits - z_mask) & z_mask;
    }
}

void texture_decode(const Texture *texture, const uint8_t *data, uint32_t *out)
{
    decode(texture, data, texture->width, texture->height, 1, NULL, out);
}

static uint32_t from_565(uint32_t value)
{
    return argb(255, widen(value >> 11, 5), widen(value >> 5, 6), widen(value, 5));
}

/* `a` and `b` weighed, each of the colour's bytes. */
static uint32_t blend(uint32_t a, uint32_t b, uint32_t of_a, uint32_t of_b)
{
    uint32_t out = 0;

    for (int shift = 0; shift < 32; shift += 8)
        out |= ((a >> shift & 0xFF) * of_a + (b >> shift & 0xFF) * of_b) / (of_a + of_b) << shift;
    return out;
}

static void decode_blocks(const Texture *texture, const uint8_t *data, uint32_t *out)
{
    const int dxt1 = texture->format == TEXTURE_FORMAT_DXT1;

    for (uint32_t top = 0; top < texture->height; top += 4)
        for (uint32_t left = 0; left < texture->width; left += 4, data += dxt1 ? 8 : 16) {
            const uint8_t *color = dxt1 ? data : data + 8;
            const uint32_t first = color[0] | (uint32_t)color[1] << 8, second = color[2] | (uint32_t)color[3] << 8;
            const uint32_t bits = color[4] | (uint32_t)color[5] << 8 | (uint32_t)color[6] << 16
                                  | (uint32_t)color[7] << 24;
            uint32_t colors[4], alphas[8] = { 0 };
            uint64_t alpha_bits = 0;

            colors[0] = from_565(first);
            colors[1] = from_565(second);
            if (first > second || !dxt1) {
                colors[2] = blend(colors[0], colors[1], 2, 1);
                colors[3] = blend(colors[0], colors[1], 1, 2);
            } else {
                colors[2] = blend(colors[0], colors[1], 1, 1);
                colors[3] = 0;
            }
            if (texture->format == TEXTURE_FORMAT_DXT5) {
                alphas[0] = data[0];
                alphas[1] = data[1];
                for (uint32_t i = 2; i < 8; i++)
                    alphas[i] = alphas[0] > alphas[1]
                                ? ((8 - i) * alphas[0] + (i - 1) * alphas[1]) / 7
                                : i < 6 ? ((6 - i) * alphas[0] + (i - 1) * alphas[1]) / 5 : i == 6 ? 0 : 255;
                for (int i = 7; i >= 2; i--)
                    alpha_bits = alpha_bits << 8 | data[i];
            }
            for (uint32_t i = 0; i < 16; i++) {
                const uint32_t x = left + i % 4, y = top + i / 4;
                uint32_t texel = colors[bits >> 2 * i & 3];

                if (texture->format == TEXTURE_FORMAT_DXT3)
                    texel = (texel & 0xFFFFFFu) | (uint32_t)(data[i / 2] >> 4 * (i & 1) & 0xF) * 17 << 24;
                else if (texture->format == TEXTURE_FORMAT_DXT5)
                    texel = (texel & 0xFFFFFFu) | alphas[alpha_bits >> 3 * i & 7] << 24;
                if (x < texture->width && y < texture->height)
                    out[y * texture->width + x] = texel;
            }
        }
}

void texture_decode_first(const Texture *texture, const uint8_t *data, const uint32_t *palette,
                          uint32_t *out)
{
    if (format_of(texture->format)->layout == LAYOUT_BLOCKS)
        decode_blocks(texture, data, out);
    else
        decode(texture, data, texture->width, texture->height, 1, palette, out);
}

static uint32_t level_size(uint32_t size, uint32_t level)
{
    return size >> level ? size >> level : 1;
}

static uint32_t level_bytes(const Texture *texture, uint32_t level)
{
    const Format *format = format_of(texture->format);
    uint32_t width = level_size(texture->width, level);
    uint32_t height = level_size(texture->height, level);

    if (format->layout == LAYOUT_LINEAR)
        return texture->pitch * height;
    if (format->layout == LAYOUT_BLOCKS)
        return (width + 3) / 4 * ((height + 3) / 4) * format->bytes;
    return width * height * level_size(depth_of(texture), level) * format->bytes;
}

static uint32_t face_bytes(const Texture *texture)
{
    uint32_t bytes = 0;

    for (uint32_t level = 0; level < texture->levels; level++)
        bytes += level_bytes(texture, level);
    /* The faces of a cube begin at multiples of 128 bytes. */
    return texture->cube ? (bytes + 127) & ~127u : bytes;
}

static void upload_all(const Entry *entry, const uint8_t *data, const uint32_t *palette)
{
    const Texture *texture = &entry->key;
    const bool blocks = format_of(texture->format)->layout == LAYOUT_BLOCKS, as_blocks = blocks && blocks_on_card;

    for (uint32_t face = 0; face < (texture->cube ? 6u : 1u); face++) {
        const uint8_t *at = data + face * face_bytes(texture);

        for (uint32_t level = 0; level < texture->levels; level++) {
            uint32_t width = level_size(texture->width, level);
            uint32_t height = level_size(texture->height, level);
            uint32_t depth = level_size(depth_of(texture), level);
            uint32_t size = level_bytes(texture, level);
            const SDL_GPUTextureRegion region = {
                .texture = entry->picture, .mip_level = level, .layer = face,
                .w = width, .h = height, .d = depth
            };
            void *room = commands_upload(&region, as_blocks ? size : width * height * depth * 4,
                                         as_blocks ? (width + 3) & ~3u : width);

            if (!room)
                return;
            if (as_blocks) {
                memcpy(room, at, size);
            } else if (blocks) {
                Texture one = *texture;

                one.width = width;
                one.height = height;
                decode_blocks(&one, at, room);
            } else {
                decode(texture, at, width, height, depth, palette, room);
            }
            at += size;
        }
    }
}

static void upload(const Entry *entry, const uint8_t *data, const uint32_t *palette)
{
    const uint64_t start = timing_start();

    upload_all(entry, data, palette);
    timing_end(TIME_TEXTURES, start);
}

static SDL_GPUTexture *create_picture(const Texture *texture)
{
    SDL_GPUTextureCreateInfo info = {
        .type = texture->cube ? SDL_GPU_TEXTURETYPE_CUBE
              : depth_of(texture) > 1 ? SDL_GPU_TEXTURETYPE_3D : SDL_GPU_TEXTURETYPE_2D,
        .format = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM,
        .usage = SDL_GPU_TEXTUREUSAGE_SAMPLER,
        .width = texture->width, .height = texture->height,
        .layer_count_or_depth = texture->cube ? 6 : depth_of(texture),
        .num_levels = texture->levels
    };
    SDL_GPUTexture *picture;

    if (blocks_on_card && texture->format == TEXTURE_FORMAT_DXT1)
        info.format = SDL_GPU_TEXTUREFORMAT_BC1_RGBA_UNORM;
    else if (blocks_on_card && texture->format == TEXTURE_FORMAT_DXT3)
        info.format = SDL_GPU_TEXTUREFORMAT_BC2_RGBA_UNORM;
    else if (blocks_on_card && texture->format == TEXTURE_FORMAT_DXT5)
        info.format = SDL_GPU_TEXTUREFORMAT_BC3_RGBA_UNORM;
    picture = SDL_CreateGPUTexture(device, &info);
    if (!picture)
        fprintf(stderr, "[GPU] no texture of %ux%u: %s\n", texture->width, texture->height,
                SDL_GetError());
    return picture;
}

static Entry *find_entry(const Texture *texture)
{
    uint64_t hash = hash_bytes(texture, sizeof *texture, 0);
    Entry *oldest = NULL;

    /* A few places further at most, then the one unused longest gives way. */
    for (uint32_t i = 0; i < 16; i++) {
        Entry *entry = &entries[(hash + i) % ENTRIES];

        if (entry->picture && !memcmp(&entry->key, texture, sizeof *texture))
            return entry;
        if (!oldest || !entry->picture || (oldest->picture && entry->used < oldest->used))
            oldest = entry;
    }
    if (oldest->picture) {
        /* Its upload may still be waiting for the flush. */
        if (oldest->drawn == commands_number())
            commands_flush();
        SDL_ReleaseGPUTexture(device, oldest->picture);
    }
    memset(oldest, 0, sizeof *oldest);
    oldest->key = *texture;
    return oldest;
}

static int usable(const Texture *texture)
{
    static uint8_t told[256];

    if (format_of(texture->format)->layout == LAYOUT_NONE) {
        if (!told[texture->format & 0xFF]++)
            fprintf(stderr, "[GPU] texture format 0x%02X is not supported\n", texture->format);
        return 0;
    }
    if (depth_of(texture) > 1 && (texture->cube || format_of(texture->format)->layout != LAYOUT_SWIZZLED)) {
        if (!told[texture->format & 0xFF]++)
            fprintf(stderr, "[GPU] a 3D texture in format 0x%02X is not supported\n", texture->format);
        return 0;
    }
    return texture->width && texture->height && texture->levels
           && (!texture_is_linear(texture->format) || texture->pitch);
}

/* Textures of the disc are flat, in one of the formats textures.arc uses. */
static int has_name(const Texture *texture)
{
    return !texture->cube && depth_of(texture) == 1
           && (texture->format == TEXTURE_FORMAT_DXT1 || texture->format == TEXTURE_FORMAT_DXT3
               || texture->format == TEXTURE_FORMAT_P8 || texture->format == TEXTURE_FORMAT_A8R8G8B8);
}

/* The game's picture, or what a pack or another controller's buttons put in its place. */
static SDL_GPUTexture *shown(Entry *entry)
{
    SDL_GPUTexture *instead;

    if (entry->known == TEXTURE_ASK_AGAIN)
        entry->known = texture_find(entry->first);
    instead = entry->known >= 0 ? texture_pack_picture(entry->known) : NULL;
    return instead ? instead : entry->picture;
}

SDL_GPUTexture *texture_picture(const Texture *wanted)
{
    Texture texture = *wanted;
    const uint8_t *data;
    const uint32_t *palette = NULL;
    uint32_t bytes, largest;
    uint64_t hash;
    Entry *entry;
    SDL_GPUTexture *picture;

    if (!usable(&texture))
        return NULL;
    largest = texture.width > texture.height ? texture.width : texture.height;
    if (depth_of(&texture) > largest)
        largest = depth_of(&texture);
    while (texture.levels > 1 && !(largest >> (texture.levels - 1)))
        texture.levels--;
    entry = find_entry(&texture);
    entry->used = frame;
    if (entry->picture && entry->checked == frame) {
        SDL_GPUTexture *picture = shown(entry);

        entry->drawn = commands_number();
        return picture;
    }

    bytes = face_bytes(&texture) * (texture.cube ? 6 : 1);
    data = guest_memory(texture.address, bytes);
    if (texture.palette_colors)
        palette = (const uint32_t *)guest_memory(texture.palette, 4ull * texture.palette_colors);
    if (!data || (texture.palette_colors && !palette))
        return NULL;
    hash = hash_bytes(data, bytes, 1);
    if (palette)
        hash = hash_bytes(palette, 4ull * texture.palette_colors, hash);
    if (!entry->picture || entry->hash != hash) {
        if (!entry->picture)
            entry->picture = create_picture(&texture);
        else if (entry->drawn == commands_number())
            commands_flush();
        if (!entry->picture)
            return NULL;
        upload(entry, data, palette);
        entry->hash = hash;
        entry->first = has_name(&texture) ? texture_key(data, level_bytes(&texture, 0)) : 0;
        entry->known = entry->first ? TEXTURE_ASK_AGAIN : TEXTURE_UNKNOWN;
    }
    entry->checked = frame;
    picture = shown(entry);
    if (entry->known >= 0)
        texture_write_out(entry->known, &texture, data, palette);
    entry->drawn = commands_number();
    return picture;
}

void textures_next_frame(void)
{
    frame++;
    if (frame % 64)
        return;
    for (int i = 0; i < ENTRIES; i++)
        if (entries[i].picture && entries[i].used + KEEP_FRAMES < frame) {
            SDL_ReleaseGPUTexture(device, entries[i].picture);
            memset(&entries[i], 0, sizeof entries[i]);
        }
}

static SDL_GPUSamplerAddressMode address_mode(uint32_t mode)
{
    return mode == 1 ? SDL_GPU_SAMPLERADDRESSMODE_REPEAT
         : mode == 2 ? SDL_GPU_SAMPLERADDRESSMODE_MIRRORED_REPEAT
                     : SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
}

static struct { uint32_t filter, address, lod; SDL_GPUSampler *sampler; } known[256];
static int known_count;

static void forget_samplers(void)
{
    for (int i = 0; i < known_count; i++)
        SDL_ReleaseGPUSampler(device, known[i].sampler);
    known_count = 0;
}

void textures_set_anisotropy(uint32_t most)
{
    if (most != anisotropy)
        forget_samplers();
    anisotropy = most;
}

SDL_GPUSampler *texture_sampler(const uint32_t *reg, int stage)
{
    const uint32_t at = 0x40u * (uint32_t)stage;
    uint32_t filter = REG(SET_TEXTURE_FILTER + at) & 0x0FFF1FFF;
    uint32_t address = REG(SET_TEXTURE_ADDRESS + at) & 0x000F0F0F;
    uint32_t lod = REG(SET_TEXTURE_CONTROL0 + at) & 0x3FFFFFF0;
    uint32_t smaller = filter >> 16 & 0xFF, larger = filter >> 24 & 0xF;
    int32_t bias = (int32_t)(filter << 19) >> 19;       /* 5.8 bits, signed */
    SDL_GPUSamplerCreateInfo info = {
        .min_filter = smaller == 1 || smaller == 3 || smaller == 5 ? SDL_GPU_FILTER_NEAREST
                                                                   : SDL_GPU_FILTER_LINEAR,
        .mag_filter = larger == 1 ? SDL_GPU_FILTER_NEAREST : SDL_GPU_FILTER_LINEAR,
        .mipmap_mode = smaller == 5 || smaller == 6 ? SDL_GPU_SAMPLERMIPMAPMODE_LINEAR
                                                    : SDL_GPU_SAMPLERMIPMAPMODE_NEAREST,
        .address_mode_u = address_mode(address & 0xF),
        .address_mode_v = address_mode(address >> 8 & 0xF),
        .address_mode_w = address_mode(address >> 16 & 0xF),
        .mip_lod_bias = (float)bias / 256.0f,
        .min_lod = (float)(lod >> 18 & 0xFFF) / 256.0f,
        .max_lod = (float)(lod >> 6 & 0xFFF) / 256.0f
    };

    for (int i = 0; i < known_count; i++)
        if (known[i].filter == filter && known[i].address == address && known[i].lod == lod)
            return known[i].sampler;
    if (smaller == 1 || smaller == 2 || smaller == 7)   /* the first level only */
        info.min_lod = info.max_lod = 0.0f;
    if (anisotropy > 1 && info.min_filter == SDL_GPU_FILTER_LINEAR
        && info.mag_filter == SDL_GPU_FILTER_LINEAR) {
        info.enable_anisotropy = true;
        info.max_anisotropy = (float)anisotropy;
    }
    if (known_count == sizeof known / sizeof known[0])
        forget_samplers();
    known[known_count].filter = filter;
    known[known_count].address = address;
    known[known_count].lod = lod;
    known[known_count].sampler = SDL_CreateGPUSampler(device, &info);
    return known[known_count++].sampler;
}
