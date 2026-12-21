#include "texture_packs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL_atomic.h>
#include <SDL3/SDL_endian.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_mutex.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_surface.h>
#include <SDL3/SDL_thread.h>

#include "commands.h"
#include "hash.h"

#define PACKS_FOLDER "Texture packs"
#define WRITTEN_FOLDER "Textures of the game"

enum {
    SLOTS = 8192,               /* a power of 2, far more than the textures of a disc */
    NAME = 64,
    JOBS = 4096,
    LARGEST = 4096,             /* side of a pack's picture */
    KEEP_FRAMES = 1200,         /* longer than textures.c keeps the game's own */
    UPLOAD_BYTES = 8 << 20,     /* of a picture, sent at once */
    DEEPEST = 4                 /* folders inside a pack */
};

typedef enum { PICTURE_WAITING, PICTURE_LOADING, PICTURE_LOADED, PICTURE_READY, PICTURE_FAILED } PictureState;

typedef struct {
    uint64_t key;               /* 0: a free slot */
    char name[NAME];
    char file[NAME];            /* the name as it can stand in a file name */
    uint32_t offset, size;      /* in textures.arc, 0 for one of ours */
    char *pack_file;            /* NULL when no pack has a picture for it */
    uint32_t *ours;             /* rows from the top */
    uint32_t width, height;     /* of `ours` */
    SDL_AtomicInt instead;      /* number of the texture shown in its place, -1: none */
    SDL_AtomicInt state;        /* PictureState, of the picture drawn for it */
    int from_pack;              /* the set the picture is from, 0: the disc or ours */
    SDL_Surface *pixels;        /* PICTURE_LOADED, rows as in the game's memory */
    SDL_GPUTexture *picture;    /* PICTURE_READY */
    uint32_t used;              /* frame */
    int written;
} Known;

typedef struct {
    int number;                 /* -1: read the packs `height` names as set `width` */
    uint32_t width, height;
    uint32_t *pixels;           /* to write out; NULL: to load */
} Job;

static SDL_GPUDevice *device;
static Known known[SLOTS];
static char game_folder[1024], user_folder[1024];
static SDL_AtomicInt ready;
static void (*with_names)(void);
static int chosen_pack, write_out;     /* as in texture_packs_set() */
/* Each choice of packs is a set with a number of its own. A picture belongs to one, and
 * pack_file may be looked at only while the set read last is the wanted one. */
static int wanted_set, asked_set;
static SDL_AtomicInt read_set;
static uint32_t frame;

static struct {
    SDL_Mutex *lock;
    SDL_Condition *more;
    Job jobs[JOBS];
    uint32_t first, count;
} queue;

uint64_t texture_key(const void *first_level, size_t bytes)
{
    return hash_bytes(first_level, bytes, 0x5458464Cu) | 1;     /* never 0, a free slot */
}

int texture_packs_ready(void)
{
    return SDL_GetAtomicInt(&ready);
}

int texture_find(uint64_t key)
{
    if (!texture_packs_ready())
        return TEXTURE_ASK_AGAIN;
    for (uint32_t i = 0; i < SLOTS; i++) {
        const uint32_t at = (uint32_t)(key + i) & (SLOTS - 1);

        if (!known[at].key)
            break;
        if (known[at].key == key)
            return (int)at;
    }
    return TEXTURE_UNKNOWN;
}

int texture_named(const char *name)
{
    for (int i = 0; i < SLOTS; i++)
        if (known[i].key && !strcmp(known[i].name, name))
            return i;
    return TEXTURE_UNKNOWN;
}

static Known *free_slot(uint64_t key)
{
    for (uint32_t i = 0; i < SLOTS; i++) {
        Known *slot = &known[(uint32_t)(key + i) & (SLOTS - 1)];

        if (!slot->key)
            return slot;
        if (slot->key == key)
            return NULL;        /* the same pixels under another name keep the first */
    }
    return NULL;
}

/* The name as it can stand in a file name; `file` has room for NAME. */
static void file_name(char *file, const char *name, size_t length)
{
    for (size_t i = 0; i < length; i++)
        file[i] = strchr("<>:\"/\\|?*", name[i]) || (unsigned char)name[i] < 32 ? '_' : name[i];
    file[length] = 0;
}

static void take_name(Known *slot, const char *name, size_t length)
{
    memcpy(slot->name, name, length);
    slot->name[length] = 0;
    file_name(slot->file, name, length);
    SDL_SetAtomicInt(&slot->instead, -1);
}

/* Reading the disc ------------------------------------------------------- */

static uint32_t read32(const uint8_t *at)
{
    uint32_t value;

    memcpy(&value, at, 4);
    return SDL_Swap32LE(value);
}

/* The renderer's name for a format of the disc's textures, 0 for one it lacks. */
static uint32_t gpu_format(uint8_t format)
{
    switch (format) {
    case 0x8C: return TEXTURE_FORMAT_A8R8G8B8;
    case 0x8D: return TEXTURE_FORMAT_P8;
    case 0x8E: return TEXTURE_FORMAT_DXT1;
    case 0x90: return TEXTURE_FORMAT_DXT3;
    default:   return 0;
    }
}

static size_t level_bytes(uint32_t format, uint32_t width, uint32_t height)
{
    switch (format) {
    case TEXTURE_FORMAT_DXT1: return (size_t)((width + 3) / 4) * ((height + 3) / 4) * 8;
    case TEXTURE_FORMAT_DXT3: return (size_t)((width + 3) / 4) * ((height + 3) / 4) * 16;
    case TEXTURE_FORMAT_P8:   return (size_t)width * height;
    default:                  return (size_t)width * height * 4;
    }
}

/* A `TXFL` entry: the name, then 20 bytes, then the levels and a palette's 256 colours. */
typedef struct {
    const char *name;
    size_t name_length;
    Texture texture;
    const uint8_t *pixels, *palette;
} DiscTexture;

static int parse(const uint8_t *entry, size_t size, DiscTexture *out)
{
    const uint8_t *name_end, *header, *end = entry + size;
    size_t bytes = 0;

    if (size < 4 + 1 + 20 || memcmp(entry, "TXFL", 4))
        return 0;
    name_end = memchr(entry + 4, 0, size - 4);
    if (!name_end || name_end - (entry + 4) >= NAME || end - (name_end + 1) < 20)
        return 0;
    header = name_end + 1;
    memset(out, 0, sizeof *out);
    out->name = (const char *)entry + 4;
    out->name_length = (size_t)(name_end - (entry + 4));
    out->texture.format = gpu_format(header[0]);
    out->texture.width = header[2] | (uint32_t)header[3] << 8;
    out->texture.height = header[4] | (uint32_t)header[5] << 8;
    out->texture.levels = read32(header + 10) & 0x20 ? header[14] | (uint32_t)header[15] << 8 : 1;
    if (!out->texture.levels)
        out->texture.levels = 1;
    out->pixels = header + 20;
    if (!out->texture.format || !out->texture.width || !out->texture.height)
        return 0;
    for (uint32_t level = 0; level < out->texture.levels; level++) {
        const uint32_t width = out->texture.width >> level, height = out->texture.height >> level;

        bytes += level_bytes(out->texture.format, width ? width : 1, height ? height : 1);
    }
    if (out->texture.format == TEXTURE_FORMAT_P8) {
        out->palette = out->pixels + bytes;
        out->texture.palette_colors = 256;
        bytes += 1024;
    }
    return bytes <= (size_t)(end - out->pixels);
}

static uint64_t key_of(const DiscTexture *texture)
{
    return texture_key(texture->pixels, level_bytes(texture->texture.format, texture->texture.width,
                                                    texture->texture.height));
}

/* The directory of textures.arc is at its end, found through the first word: the
 * number of entries, then for each a word, the offset, the size, the name and 8 bytes. */
typedef struct {
    const uint8_t *arc;
    size_t size;
    uint32_t at, left;
} Directory;

/* The number of entries. */
static uint32_t directory_open(Directory *directory, const uint8_t *arc, size_t size)
{
    memset(directory, 0, sizeof *directory);
    directory->arc = arc;
    directory->size = size;
    if (size >= 8 && read32(arc) <= size - 4) {
        directory->left = read32(arc + read32(arc));
        directory->at = read32(arc) + 4;
    }
    return directory->left;
}

/* The next entry that is a texture; 0 at the end. */
static int directory_next(Directory *directory, DiscTexture *texture, uint32_t *offset, uint32_t *bytes)
{
    const uint8_t *arc = directory->arc;
    const size_t size = directory->size;

    while (directory->left && directory->at + 12 < size) {
        const uint8_t *end = memchr(arc + directory->at + 12, 0, size - directory->at - 12);

        if (!end)
            break;
        *offset = read32(arc + directory->at + 4);
        *bytes = read32(arc + directory->at + 8);
        directory->at = (uint32_t)(end - arc) + 1 + 8;
        directory->left--;
        if (*offset <= size && *bytes <= size - *offset && parse(arc + *offset, *bytes, texture))
            return 1;
    }
    directory->left = 0;
    return 0;
}

static int read_names(void)
{
    char path[1100];
    size_t size;
    uint8_t *arc;
    Directory directory;
    DiscTexture texture;
    uint32_t offset, bytes;
    int count = 0;

    snprintf(path, sizeof path, "%s/textures.arc", game_folder);
    arc = SDL_LoadFile(path, &size);
    if (!arc) {
        fprintf(stderr, "[TEXTURES] no names: %s\n", SDL_GetError());
        return 0;
    }
    directory_open(&directory, arc, size);
    while (directory_next(&directory, &texture, &offset, &bytes)) {
        const uint64_t key = key_of(&texture);
        Known *slot = free_slot(key);

        if (!slot)
            continue;
        slot->key = key;
        take_name(slot, texture.name, texture.name_length);
        slot->offset = offset;
        slot->size = bytes;
        count++;
    }
    SDL_free(arc);
    return count;
}

/* Packs ------------------------------------------------------------------- */

typedef struct {
    char **names;
    int count, room;
} List;

static SDL_EnumerationResult SDLCALL collect(void *data, const char *folder, const char *name)
{
    List *list = data;

    (void)folder;
    if (list->count == list->room) {
        char **more = realloc(list->names, sizeof *more * (size_t)(list->room ? list->room * 2 : 64));

        if (!more)
            return SDL_ENUM_FAILURE;
        list->names = more;
        list->room = list->room ? list->room * 2 : 64;
    }
    list->names[list->count++] = SDL_strdup(name);
    return SDL_ENUM_CONTINUE;
}

static int by_name(const void *a, const void *b)
{
    return SDL_strcasecmp(*(char *const *)a, *(char *const *)b);
}

static Known *by_file(const char *file, size_t length)
{
    for (int i = 0; i < SLOTS; i++)
        if (known[i].key && !SDL_strncasecmp(known[i].file, file, length) && !known[i].file[length])
            return &known[i];
    return NULL;
}

/* The pictures of a folder: first its own files, then its folders by name. The
 * first picture found for a texture is the one drawn. */
static int scan(const char *folder, int depth)
{
    List list = { 0 };
    int found = 0;

    SDL_EnumerateDirectory(folder, collect, &list);
    SDL_qsort(list.names, (size_t)list.count, sizeof *list.names, by_name);
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < list.count; i++) {
            char path[1400];
            SDL_PathInfo info;
            size_t length = strlen(list.names[i]);

            snprintf(path, sizeof path, "%s/%s", folder, list.names[i]);
            if (!SDL_GetPathInfo(path, &info))
                continue;
            if (pass == 1 && info.type == SDL_PATHTYPE_DIRECTORY && depth < DEEPEST) {
                found += scan(path, depth + 1);
            } else if (pass == 0 && info.type == SDL_PATHTYPE_FILE && length > 4
                       && !SDL_strcasecmp(list.names[i] + length - 4, ".png")) {
                Known *slot = by_file(list.names[i], length - 4);

                if (slot && !slot->pack_file) {
                    slot->pack_file = SDL_strdup(path);
                    found++;
                }
            }
        }
    for (int i = 0; i < list.count; i++)
        SDL_free(list.names[i]);
    free(list.names);
    return found;
}

int texture_pack_key(const char *folder)
{
    return 2 + (int)(hash_bytes(folder, strlen(folder), 0x5041434Bu) % 0x7FFFFFFDu);
}

/* On the worker. The files are looked for again, so a changed pack needs no restart. */
static void read_packs(int set, int pack)
{
    char folder[1200], path[1300];
    List list = { 0 };
    int found = 0;

    for (int i = 0; i < SLOTS; i++) {
        SDL_free(known[i].pack_file);
        known[i].pack_file = NULL;
    }
    snprintf(folder, sizeof folder, "%s/" PACKS_FOLDER, user_folder);
    if (pack == TEXTURE_PACKS_ALL) {
        found = scan(folder, 0);
    } else {
        SDL_EnumerateDirectory(folder, collect, &list);
        for (int i = 0; i < list.count; i++) {
            if (texture_pack_key(list.names[i]) == pack) {
                snprintf(path, sizeof path, "%s/%s", folder, list.names[i]);
                found += scan(path, 1);
            }
            SDL_free(list.names[i]);
        }
        free(list.names);
    }
    fprintf(stderr, "[TEXTURES] %d pictures from packs (texture-packs %d)\n", found, pack);
    SDL_SetAtomicInt(&read_set, set);
}

/* The worker ------------------------------------------------------------- */

/* The colours as the game has them in memory: on the disc red comes first, blue third. */
static void memory_palette(uint32_t *palette, const uint8_t *disc)
{
    for (int i = 0; i < 256; i++, disc += 4)
        palette[i] = (uint32_t)disc[3] << 24 | (uint32_t)disc[0] << 16 | (uint32_t)disc[1] << 8 | disc[2];
}

static uint32_t *disc_pixels(const Known *slot, uint32_t *width, uint32_t *height)
{
    char path[1100];
    SDL_IOStream *file;
    uint8_t *entry = malloc(slot->size ? slot->size : 1);
    uint32_t *pixels = NULL, palette[256];
    DiscTexture texture;

    snprintf(path, sizeof path, "%s/textures.arc", game_folder);
    file = SDL_IOFromFile(path, "rb");
    if (entry && file && SDL_SeekIO(file, slot->offset, SDL_IO_SEEK_SET) >= 0
        && SDL_ReadIO(file, entry, slot->size) == slot->size && parse(entry, slot->size, &texture)
        && (pixels = malloc(4ull * texture.texture.width * texture.texture.height)) != NULL) {
        if (texture.palette)
            memory_palette(palette, texture.palette);
        texture_decode_first(&texture.texture, texture.pixels, palette, pixels);
        *width = texture.texture.width;
        *height = texture.texture.height;
    }
    if (file)
        SDL_CloseIO(file);
    free(entry);
    return pixels;
}

/* Rows the other way round: files keep them from the top, the game from the bottom. */
static void flip(uint32_t *pixels, uint32_t width, uint32_t height)
{
    for (uint32_t y = 0; y < height / 2; y++)
        for (uint32_t x = 0; x < width; x++) {
            uint32_t *a = pixels + y * width + x, *b = pixels + (height - 1 - y) * width + x, keep = *a;

            *a = *b;
            *b = keep;
        }
}

uint32_t *texture_disc_pixels(int number, uint32_t *width, uint32_t *height)
{
    uint32_t *pixels;

    if (number < 0 || number >= SLOTS || !known[number].size)
        return NULL;
    pixels = disc_pixels(&known[number], width, height);
    if (pixels)
        flip(pixels, *width, *height);
    return pixels;
}

static SDL_Surface *surface_of(uint32_t *pixels, uint32_t width, uint32_t height)
{
    SDL_Surface *surface = SDL_CreateSurface((int)width, (int)height, SDL_PIXELFORMAT_ARGB8888);

    if (surface)
        for (uint32_t y = 0; y < height; y++)
            memcpy((uint8_t *)surface->pixels + y * (uint32_t)surface->pitch, pixels + y * width, 4ull * width);
    return surface;
}

static void load(int number, int from_pack)
{
    Known *slot = &known[number];
    SDL_Surface *pixels = NULL;

    if (from_pack) {
        SDL_Surface *png = SDL_LoadPNG(slot->pack_file);

        if (png) {
            pixels = SDL_ConvertSurface(png, SDL_PIXELFORMAT_ARGB8888);
            SDL_DestroySurface(png);
        }
        if (pixels && (pixels->w > LARGEST || pixels->h > LARGEST)) {
            SDL_DestroySurface(pixels);
            pixels = NULL;
            SDL_SetError("larger than %d", LARGEST);
        }
        if (pixels)
            SDL_FlipSurface(pixels, SDL_FLIP_VERTICAL);
        else
            fprintf(stderr, "[TEXTURES] %s: %s\n", slot->pack_file, SDL_GetError());
    } else if (slot->ours) {
        uint32_t *copy = malloc(4ull * slot->width * slot->height);

        if (copy) {
            memcpy(copy, slot->ours, 4ull * slot->width * slot->height);
            flip(copy, slot->width, slot->height);
            pixels = surface_of(copy, slot->width, slot->height);
            free(copy);
        }
    } else {
        uint32_t width, height, *decoded = disc_pixels(slot, &width, &height);

        if (decoded) {
            pixels = surface_of(decoded, width, height);
            free(decoded);
        }
    }
    slot->pixels = pixels;
    SDL_SetAtomicInt(&slot->state, pixels ? PICTURE_LOADED : PICTURE_FAILED);
}

/* Under another name first, so that a program that ends meanwhile leaves no half file
 * that would count as written. */
int texture_save_png(SDL_Surface *surface, const char *path)
{
    char draft[1400];

    snprintf(draft, sizeof draft, "%s.new", path);
    return surface && SDL_SavePNG(surface, draft) && SDL_RenamePath(draft, path);
}

static void write_picture(const Job *job)
{
    static int told;
    char folder[1200], path[1300];
    SDL_Surface *surface;

    snprintf(folder, sizeof folder, "%s/" WRITTEN_FOLDER, user_folder);
    snprintf(path, sizeof path, "%s/%s.png", folder, known[job->number].file);
    if (!SDL_GetPathInfo(path, NULL)) {
        SDL_CreateDirectory(folder);
        flip(job->pixels, job->width, job->height);
        surface = surface_of(job->pixels, job->width, job->height);
        if (!texture_save_png(surface, path))
            fprintf(stderr, "[TEXTURES] cannot write %s: %s\n", path, SDL_GetError());
        else if (!told++)
            fprintf(stderr, "[TEXTURES] writing the game's textures to %s\n", folder);
        SDL_DestroySurface(surface);
    }
    free(job->pixels);
}

/* Whether `key` comes for the first time; `seen` has SLOTS. */
static int first_time(uint64_t *seen, uint64_t key)
{
    for (uint32_t i = 0; i < SLOTS; i++) {
        uint64_t *slot = &seen[(uint32_t)(key + i) & (SLOTS - 1)];

        if (*slot == key)
            return 0;
        if (!*slot) {
            *slot = key;
            return 1;
        }
    }
    return 0;
}

int texture_packs_each(const char *game, TextureTake take, void *data, SDL_AtomicInt *done, SDL_AtomicInt *total)
{
    char path[1300], file[NAME];
    size_t size;
    uint8_t *arc;
    uint64_t *seen;
    Directory directory;
    DiscTexture texture;
    uint32_t offset, bytes;
    int count = 0, going = 1;

    snprintf(path, sizeof path, "%s/textures.arc", game);
    arc = SDL_LoadFile(path, &size);
    seen = calloc(SLOTS, sizeof *seen);
    if (!arc || !seen) {
        fprintf(stderr, "[TEXTURES] cannot read %s: %s\n", path, SDL_GetError());
        SDL_free(arc);
        free(seen);
        return -1;
    }
    SDL_SetAtomicInt(total, (int)directory_open(&directory, arc, size));
    while (going && directory_next(&directory, &texture, &offset, &bytes)) {
        const uint32_t width = texture.texture.width, height = texture.texture.height;
        uint32_t palette[256], *pixels;

        SDL_SetAtomicInt(done, SDL_GetAtomicInt(total) - (int)directory.left);
        if (!first_time(seen, key_of(&texture)) || !(pixels = malloc(4ull * width * height)))
            continue;
        if (texture.palette)
            memory_palette(palette, texture.palette);
        texture_decode_first(&texture.texture, texture.pixels, palette, pixels);
        flip(pixels, width, height);
        file_name(file, texture.name, texture.name_length);
        going = take(data, file, width, height, pixels);
        free(pixels);
        count++;
    }
    SDL_SetAtomicInt(done, SDL_GetAtomicInt(total));
    SDL_free(arc);
    free(seen);
    return count;
}

typedef struct {
    char folder[1200];
    int written;
} Writing;

static int write_one(void *data, const char *file, uint32_t width, uint32_t height, uint32_t *pixels)
{
    Writing *writing = data;
    char path[1300];
    SDL_Surface *surface;

    snprintf(path, sizeof path, "%s/%s.png", writing->folder, file);
    if (SDL_GetPathInfo(path, NULL))
        return 1;
    surface = surface_of(pixels, width, height);
    if (texture_save_png(surface, path))
        writing->written++;
    else
        fprintf(stderr, "[TEXTURES] cannot write %s: %s\n", path, SDL_GetError());
    SDL_DestroySurface(surface);
    return 1;
}

int texture_packs_write_all(const char *game, const char *user, SDL_AtomicInt *done, SDL_AtomicInt *total)
{
    Writing writing = { .written = 0 };

    snprintf(writing.folder, sizeof writing.folder, "%s/" WRITTEN_FOLDER, user);
    SDL_CreateDirectory(writing.folder);
    if (texture_packs_each(game, write_one, &writing, done, total) < 0)
        return -1;
    fprintf(stderr, "[TEXTURES] %d of the disc's textures written to %s\n", writing.written, writing.folder);
    return writing.written;
}

static int SDLCALL work(void *unused)
{
    char packs[1200];
    int names;

    (void)unused;
    SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_LOW);
    names = read_names();
    /* Our own pictures first, so that packs can replace them as well. */
    if (with_names)
        with_names();
    snprintf(packs, sizeof packs, "%s/" PACKS_FOLDER, user_folder);
    SDL_CreateDirectory(packs);
    fprintf(stderr, "[TEXTURES] %d names from the disc, packs in %s\n", names, packs);
    SDL_SetAtomicInt(&ready, 1);
    for (;;) {
        Job job;

        SDL_LockMutex(queue.lock);
        while (!queue.count)
            SDL_WaitCondition(queue.more, queue.lock);
        job = queue.jobs[queue.first];
        queue.first = (queue.first + 1) % JOBS;
        queue.count--;
        SDL_UnlockMutex(queue.lock);
        if (job.number < 0)
            read_packs((int)job.width, (int)job.height);
        else if (job.pixels)
            write_picture(&job);
        else
            load(job.number, (int)job.width);
    }
    return 0;
}

static int push(Job job)
{
    int pushed = 0;

    SDL_LockMutex(queue.lock);
    if (queue.count < JOBS) {
        queue.jobs[(queue.first + queue.count) % JOBS] = job;
        queue.count++;
        pushed = 1;
        SDL_SignalCondition(queue.more);
    }
    SDL_UnlockMutex(queue.lock);
    return pushed;
}

void texture_packs_start(SDL_GPUDevice *gpu, const char *game, const char *user, void (*names_read)(void))
{
    SDL_Thread *thread;

    device = gpu;
    with_names = names_read;
    SDL_strlcpy(game_folder, game, sizeof game_folder);
    SDL_strlcpy(user_folder, user, sizeof user_folder);
    queue.lock = SDL_CreateMutex();
    queue.more = SDL_CreateCondition();
    thread = SDL_CreateThread(work, "textures", NULL);
    if (thread)
        SDL_DetachThread(thread);
}

/* On the renderer's thread ------------------------------------------------ */

static void release(Known *slot)
{
    const int state = SDL_GetAtomicInt(&slot->state);

    if (state != PICTURE_READY && state != PICTURE_LOADED)
        return;
    if (slot->picture)
        SDL_ReleaseGPUTexture(device, slot->picture);
    SDL_DestroySurface(slot->pixels);
    slot->picture = NULL;
    slot->pixels = NULL;
    SDL_SetAtomicInt(&slot->state, PICTURE_WAITING);
}

static int upload(Known *slot)
{
    SDL_Surface *pixels = slot->pixels;
    const uint32_t width = (uint32_t)pixels->w, height = (uint32_t)pixels->h;
    const uint32_t rows_at_once = UPLOAD_BYTES / (width * 4) ? UPLOAD_BYTES / (width * 4) : 1;
    SDL_GPUTextureCreateInfo info = {
        .type = SDL_GPU_TEXTURETYPE_2D, .format = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM,
        .usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET,
        .width = width, .height = height, .layer_count_or_depth = 1, .num_levels = 1
    };
    int done = 1;

    while ((width > height ? width : height) >> info.num_levels)
        info.num_levels++;
    slot->picture = SDL_CreateGPUTexture(device, &info);
    for (uint32_t y = 0; slot->picture && done && y < height; y += rows_at_once) {
        const uint32_t rows = height - y < rows_at_once ? height - y : rows_at_once;
        const SDL_GPUTextureRegion region = { .texture = slot->picture, .y = y, .w = width, .h = rows, .d = 1 };
        uint8_t *room = commands_upload(&region, width * 4 * rows, width);

        done = room != NULL;
        for (uint32_t row = 0; done && row < rows; row++)
            memcpy(room + 4ull * width * row, (uint8_t *)pixels->pixels + (size_t)pixels->pitch * (y + row),
                   4ull * width);
    }
    SDL_DestroySurface(pixels);
    slot->pixels = NULL;
    if (!slot->picture || !done) {
        fprintf(stderr, "[TEXTURES] no picture for %s: %s\n", slot->name, SDL_GetError());
        if (slot->picture)
            SDL_ReleaseGPUTexture(device, slot->picture);
        slot->picture = NULL;
        SDL_SetAtomicInt(&slot->state, PICTURE_FAILED);
        return 0;
    }
    if (info.num_levels > 1)
        commands_mipmaps(slot->picture);
    SDL_SetAtomicInt(&slot->state, PICTURE_READY);
    return 1;
}

static SDL_GPUTexture *picture_of(int number, int from_pack)
{
    Known *slot = &known[number];

    switch (SDL_GetAtomicInt(&slot->state)) {
    case PICTURE_WAITING:
        slot->from_pack = from_pack;
        SDL_SetAtomicInt(&slot->state, PICTURE_LOADING);
        if (!push((Job){ .number = number, .width = (uint32_t)from_pack }))
            SDL_SetAtomicInt(&slot->state, PICTURE_WAITING);
        return NULL;
    case PICTURE_LOADED:
        if (slot->from_pack != from_pack) {
            release(slot);
            return NULL;
        }
        if (!upload(slot))
            return NULL;
        slot->used = frame;
        return slot->picture;
    case PICTURE_READY:
        if (slot->from_pack != from_pack) {
            release(slot);
            return NULL;
        }
        slot->used = frame;
        return slot->picture;
    case PICTURE_FAILED:
        if (slot->from_pack != from_pack)
            SDL_SetAtomicInt(&slot->state, PICTURE_WAITING);
        return NULL;
    default:
        return NULL;
    }
}

SDL_GPUTexture *texture_pack_picture(int number)
{
    const int set = chosen_pack && SDL_GetAtomicInt(&read_set) == wanted_set ? wanted_set : 0;
    int instead;

    if (number < 0 || number >= SLOTS)
        return NULL;
    instead = SDL_GetAtomicInt(&known[number].instead);
    if (instead >= 0)
        return picture_of(instead, set && known[instead].pack_file ? set : 0);
    return set && known[number].pack_file ? picture_of(number, set) : NULL;
}

void texture_show_instead(int number, int instead)
{
    if (number >= 0 && number < SLOTS && instead < SLOTS)
        SDL_SetAtomicInt(&known[number].instead, instead);
}

int texture_add(const char *name, uint32_t width, uint32_t height, const uint32_t *pixels)
{
    Known *slot = free_slot(hash_bytes(name, strlen(name), 0x4F555253u) | 1);

    if (!slot || strlen(name) >= NAME || !width || !height || width > LARGEST || height > LARGEST)
        return -1;
    slot->ours = malloc(4ull * width * height);
    if (!slot->ours)
        return -1;
    memcpy(slot->ours, pixels, 4ull * width * height);
    slot->width = width;
    slot->height = height;
    take_name(slot, name, strlen(name));
    slot->key = hash_bytes(name, strlen(name), 0x4F555253u) | 1;
    return (int)(slot - known);
}

void texture_write_out(int number, const Texture *texture, const uint8_t *data, const uint32_t *palette)
{
    Known *slot;
    uint32_t *pixels;

    if (!write_out || number < 0 || number >= SLOTS)
        return;
    slot = &known[number];
    if (slot->written || !slot->size)
        return;
    pixels = malloc(4ull * texture->width * texture->height);
    if (!pixels)
        return;
    texture_decode_first(texture, data, palette, pixels);
    if (push((Job){ number, texture->width, texture->height, pixels }))
        slot->written = 1;
    else
        free(pixels);
}

void texture_packs_set(int pack, int write)
{
    write_out = write;
    if (pack != chosen_pack) {
        commands_finish();
        for (int i = 0; i < SLOTS; i++)
            if (known[i].from_pack)
                release(&known[i]);
        chosen_pack = pack;
        wanted_set++;
    }
    /* A full queue takes it in a later frame. */
    if (pack && asked_set != wanted_set
        && push((Job){ .number = -1, .width = (uint32_t)wanted_set, .height = (uint32_t)pack }))
        asked_set = wanted_set;
}

void texture_packs_next_frame(void)
{
    frame++;
    if (frame % 64)
        return;
    for (int i = 0; i < SLOTS; i++)
        if (known[i].picture && known[i].used + KEEP_FRAMES < frame)
            release(&known[i]);
}
