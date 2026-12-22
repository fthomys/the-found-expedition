#include "remaster.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#ifndef _WIN32
#include <sys/stat.h>
#endif

#include "../gpu/texture_packs.h"
#include "../log.h"
#include "checkpoint.h"
#include "system_tools.h"
#include "upscale.h"

/* Files that never change: the sums are of what was tried here. */
typedef struct {
    const char *url, *sha256;
    int bytes;
} Download;

#define RELEASE "https://github.com/xinntao/Real-ESRGAN/releases/download/v0.2.5.0/realesrgan-ncnn-vulkan-20220424-"
#ifdef _WIN32
#define PROGRAM "realesrgan-ncnn-vulkan.exe"
static const Download program = { RELEASE "windows.zip", "abc02804e17982a3be33675e4d471e91ea374e65b70167abc09e31acb412802d",
                                  45474481 };
#elif defined(__APPLE__)
#define PROGRAM "realesrgan-ncnn-vulkan"
static const Download program = { RELEASE "macos.zip", "e0ad05580abfeb25f8d8fb55aaf7bedf552c375b5b4d9bd3c8d59764d2cc333a",
                                  51817124 };
#else
#define PROGRAM "realesrgan-ncnn-vulkan"
#ifdef __x86_64__
static const Download program = { RELEASE "ubuntu.zip", "e5aa6eb131234b87c0c51f82b89390f5e3e642b7b70f2b9bbe95b6a285a40c96",
                                  46931474 };
#else
static const Download program = { NULL, NULL, 0 };
#endif
#endif

#define KIM "https://huggingface.co/Kim2091/UltraSharp/resolve/920fe218c211f831b43cb30327f203e2b59f5dab/NCNN/4x-UltraSharp-fp16"
#define UPSCAYL "https://raw.githubusercontent.com/upscayl/upscayl/a00d55fee90e0f9435d5eaa86e76700df8199af8/resources/models/remacri-4x"
#define VENOMALIA "https://raw.githubusercontent.com/Venomalia/HDcube/3c54c279db572a22c80f341aeedf6639c39ad238/v3/4xHDcube3_500k.pth"
#define CUSTOM "https://raw.githubusercontent.com/upscayl/custom-models/4b6d2cfa59c7442af115dfc6e50fd8d7d40b96ef/models/4xNomos8kSC"
const RemasterModel remaster_models[REMASTER_MODELS] = {
    [REMASTER_ULTRASHARP] = { "UltraSharp", "Kim2091", "CC BY-NC-SA 4.0" },
    [REMASTER_HDCUBE] = { "HDCube 3", "Venomalia", "CC BY-NC-SA 4.0" },
    [REMASTER_REMACRI] = { "Remacri", "FoolhardyVEVO", "CC BY-NC-SA 4.0" },
    [REMASTER_NOMOS] = { "Nomos8kSC", "Philip Hofmann", "CC BY 4.0", true }
};
/* How the layers follow each other, and their weights. Without a file of its own for the
 * first, a model has the layers of Real-ESRGAN and its weights as PyTorch keeps them. */
static const Download model_files[REMASTER_MODELS][2] = {
    [REMASTER_ULTRASHARP] = {
        { KIM ".param", "0332002123306541c803cd675280eee7f9cdd96f0804a47129f86ebbf9ed4174", 165579 },
        { KIM ".bin", "713ce69a8642b1907cc24da7573560dcc933faf0c74e48ab0b3b379245618701", 33424520 } },
    [REMASTER_HDCUBE] = {
        { NULL, NULL, 0 }, { VENOMALIA, "fdffd8999df0f99d581888f78acb29e1c32f72f791691a29fcaa421319acc131", 67020101 } },
    [REMASTER_REMACRI] = {
        { UPSCAYL ".param", "859ecba5b3592ecf3e76c93bed65e9f627b5236dd696aae5a84ecf8c93ab65ce", 140295 },
        { UPSCAYL ".bin", "a43be595c0d743314c30b50fe7ef188be0c61cc55c46ce81adb79ba4b3c3fb7a", 33424520 } },
    [REMASTER_NOMOS] = {
        { CUSTOM ".param", "4576ed5c2fc5fa250d3c3d585ef02248f26abdfc1867088078f501fe71e5d61e", 108039 },
        { CUSTOM ".bin", "da16e3880d87b177b7c6b659bbd880f8a101b868eb9ebc08d69eaa6d3edc4517", 33424520 } }
};
/* The program knows how to treat a model only by this name, in a folder called models. */
#define MODEL_NAME "realesrgan-x4plus"
/* In the folder of a pack. */
#define METHOD_FILE "remaster.txt"
enum { METHOD = 2 };
static const char *const model_ends[2] = { ".param", ".bin" };

enum { TEST_PICTURES = 6, TEST_SIZE = 256, TEST_SECONDS = 180, STILL_SECONDS = 300, NAME = 80 };
/* The upscaler adds TILE_EDGE pixels on each side of a tile and has two of them computed at once. */
enum { SMALLEST_TILE = 32, TEST_TILE = 64, TILE_EDGE = 10, TILES_AT_ONCE = 2 };
static const Sint64 room_needed = 2ll << 30;

typedef struct {
    char name[NAME];
    Upscale plan;
    bool waits;                 /* for the upscaler */
} Item;

static SDL_AtomicInt state, cancelled, done, all, seconds;
static SDL_Thread *thread;
static int model;
static RemasterReport report;   /* written before the state that shows it */
static char tools[1100], program_path[1300], model_folder[1300], work[1200], pack_folder[1200], game_folder[1200];
static Item *items;
static int item_count, item_room;
static int again;               /* of them, those the pack has from an older method */
static SDL_Time made_since;
static double item_pixels, pixels_a_second;
static int tile;                /* how much of a picture the card gets at once, each way */
static int cards, real_cards;
static char said[400];          /* the upscaler's last complaint */

static bool stopped(void)
{
    return SDL_GetAtomicInt(&cancelled) != 0;
}

static bool exists(const char *path)
{
    return SDL_GetPathInfo(path, NULL);
}

static bool fail(RemasterProblem problem, const char *detail)
{
    if (stopped()) {
        log_line(LOG_INFO, "remaster", "cancelled");
        SDL_SetAtomicInt(&state, REMASTER_CANCELLED);
        return false;
    }
    report.problem = problem;
    SDL_strlcpy(report.detail, detail ? detail : "", sizeof report.detail);
    log_line(LOG_WARN, "remaster", "failed (%d): %s", (int)problem, report.detail);
    SDL_SetAtomicInt(&state, REMASTER_FAILED);
    return false;
}

static void folder_of_pack(char *folder, size_t room, const char *user_dir, int which)
{
    SDL_snprintf(folder, room, "%s/Texture packs/%s", user_dir, remaster_pack(which));
}

static void set_paths(const char *user_dir)
{
    SDL_snprintf(tools, sizeof tools, "%s/Upscaler", user_dir);
    SDL_snprintf(program_path, sizeof program_path, "%s/%s", tools, PROGRAM);
    SDL_snprintf(model_folder, sizeof model_folder, "%s/models/%s", tools, remaster_models[model].name);
    SDL_snprintf(work, sizeof work, "%s/work", tools);
    folder_of_pack(pack_folder, sizeof pack_folder, user_dir, model);
}

static void model_path(char *path, size_t room, int part)
{
    SDL_snprintf(path, room, "%s/%s%s", model_folder, MODEL_NAME, model_ends[part]);
}

const char *remaster_pack(int which)
{
    static const char *const names[REMASTER_MODELS] = {
        [REMASTER_ULTRASHARP] = "Remaster UltraSharp", [REMASTER_HDCUBE] = "Remaster HDCube 3",
        [REMASTER_REMACRI] = "Remaster Remacri", [REMASTER_NOMOS] = "Remaster Nomos8kSC"
    };

    return names[which];
}

int remaster_missing(int which, const char *user_dir)
{
    char path[1400];
    Sint64 bytes = 0;

    if (remaster_working())
        return 0;
    model = which;
    set_paths(user_dir);
    if (!exists(program_path))
        bytes += program.bytes;
    for (int part = 0; part < 2; part++) {
        model_path(path, sizeof path, part);
        if (!exists(path))
            bytes += model_files[which][part].bytes;
    }
    return (int)((bytes + (1 << 20) - 1) >> 20);
}

typedef struct {
    const char *path;
    int before;                 /* megabytes of the files before this one */
    SDL_AtomicInt ended;
} Watch;

/* curl writes the file; how large it is by now shows how far it is. */
static int SDLCALL watch_file(void *data)
{
    Watch *watch = data;

    while (!SDL_GetAtomicInt(&watch->ended)) {
        SDL_PathInfo info;

        if (SDL_GetPathInfo(watch->path, &info))
            SDL_SetAtomicInt(&done, watch->before + (int)(info.size >> 20));
        SDL_Delay(150);
    }
    return 0;
}

static bool load(const Download *what, const char *to, int *loaded)
{
    const char *stand_in = SDL_getenv("FE_UPSCALER_URL"), *name = strrchr(what->url, '/') + 1;
    char draft[1500], url[1200], why[300] = "";
    Watch watch = { .path = draft, .before = *loaded };
    SDL_Thread *watcher;
    Fetched result;

    SDL_snprintf(draft, sizeof draft, "%s.new", to);
    /* A stand-in for the net, for tests. */
    if (stand_in && *stand_in)
        SDL_snprintf(url, sizeof url, "%s/%s", stand_in, name);
    else
        SDL_strlcpy(url, what->url, sizeof url);
    log_line(LOG_INFO, "remaster", "loading %s", url);
    watcher = SDL_CreateThread(watch_file, "download", &watch);
    result = tool_fetch(url, draft, NULL, &cancelled, why, sizeof why);
    SDL_SetAtomicInt(&watch.ended, 1);
    SDL_WaitThread(watcher, NULL);
    if (result != FETCHED) {
        SDL_RemovePath(draft);
        return fail(REMASTER_NO_NET, why);
    }
    if (!file_has_sha256(draft, what->sha256)) {
        SDL_RemovePath(draft);
        return fail(REMASTER_DAMAGED, name);
    }
    *loaded += what->bytes >> 20;
    SDL_SetAtomicInt(&done, *loaded);
    return SDL_RenamePath(draft, to) || fail(REMASTER_NOT_WRITTEN, SDL_GetError());
}

static bool unpack(const char *zip, const char *into)
{
    char inside[1500];

    SDL_SetAtomicInt(&state, REMASTER_UNPACKING);
    SDL_snprintf(inside, sizeof inside, "%s/%s", into, PROGRAM);
#ifdef _WIN32
    {
        char tar[300];

        SDL_snprintf(tar, sizeof tar, "%s\\System32\\tar.exe", SDL_getenv("SystemRoot") ? SDL_getenv("SystemRoot") : "");
        tool_run((const char *const[]){ exists(tar) ? tar : "tar", "-xf", zip, "-C", into, NULL }, &cancelled);
    }
#elif defined(__APPLE__)
    tool_run((const char *const[]){ "tar", "-xf", zip, "-C", into, NULL }, &cancelled);
#else
    /* The tar of Linux does not know zip, and which of these is there differs. */
    tool_run((const char *const[]){ "unzip", "-q", "-o", zip, "-d", into, NULL }, &cancelled);
    if (!exists(inside) && !stopped())
        tool_run((const char *const[]){ "bsdtar", "-xf", zip, "-C", into, NULL }, &cancelled);
    if (!exists(inside) && !stopped())
        tool_run((const char *const[]){ "python3", "-m", "zipfile", "-e", zip, into, NULL }, &cancelled);
#endif
    return exists(inside) && !stopped();
}

/* The program, its one library and the layers of its own model; the rest of the package is
 * models and examples. */
static bool get_program(int *loaded)
{
    static const char *const wanted[] = { PROGRAM, "vcomp140.dll", "models/" MODEL_NAME ".param", "README_windows.md",
                                          "README_ubuntu.md", "README_macos.md" };
    char zip[1300], fresh[1300], from[1500], to[1500];

    SDL_snprintf(to, sizeof to, "%s/models", tools);
    SDL_CreateDirectory(to);
    SDL_snprintf(zip, sizeof zip, "%s/upscaler.zip", tools);
    SDL_snprintf(fresh, sizeof fresh, "%s/unpacked", tools);
    if (!load(&program, zip, loaded))
        return false;
    remove_tree(fresh);
    SDL_CreateDirectory(fresh);
    if (!unpack(zip, fresh)) {
        remove_tree(fresh);
        SDL_RemovePath(zip);
        return fail(REMASTER_NOT_UNPACKED, SDL_GetError());
    }
    /* The program last: when it is there, everything is. */
    for (int i = (int)SDL_arraysize(wanted) - 1; i >= 0; i--) {
        SDL_snprintf(from, sizeof from, "%s/%s", fresh, wanted[i]);
        SDL_snprintf(to, sizeof to, "%s/%s", tools, wanted[i]);
        if (!exists(from))
            continue;
#ifndef _WIN32
        if (!i)
            chmod(from, 0755);
#endif
        if (!SDL_RenamePath(from, to))
            return fail(REMASTER_NOT_WRITTEN, SDL_GetError());
    }
    remove_tree(fresh);
    SDL_RemovePath(zip);
    return true;
}

static bool get_part(int part, const char *path, int *loaded)
{
    const Download *what = &model_files[model][part];
    char from[1400], draft[1500];

    if (!what->url) {
        SDL_snprintf(from, sizeof from, "%s/models/%s.param", tools, MODEL_NAME);
        return SDL_CopyFile(from, path) || fail(REMASTER_NOT_WRITTEN, SDL_GetError());
    }
    if (model_files[model][0].url)
        return load(what, path, loaded);
    SDL_snprintf(from, sizeof from, "%s/downloaded.pth", model_folder);
    SDL_snprintf(draft, sizeof draft, "%s.new", path);
    if (!load(what, from, loaded))
        return false;
    SDL_SetAtomicInt(&state, REMASTER_UNPACKING);
    if (!checkpoint_convert(from, draft) || !SDL_RenamePath(draft, path))
        return fail(REMASTER_NOT_WRITTEN, SDL_GetError());
    SDL_RemovePath(from);
    return true;
}

static bool get_all(void)
{
    char path[1400];
    int loaded = 0;

    if (!program.url)
        return fail(REMASTER_NO_SYSTEM, NULL);
    if (!exists(program_path) && !get_program(&loaded))
        return false;
    SDL_CreateDirectory(model_folder);
    for (int part = 0; part < 2; part++) {
        model_path(path, sizeof path, part);
        SDL_SetAtomicInt(&state, exists(path) ? SDL_GetAtomicInt(&state) : REMASTER_LOADING);
        if (!exists(path) && !get_part(part, path, &loaded))
            return false;
    }
    return true;
}

typedef struct {
    SDL_Process *process;
    SDL_IOStream *output;
    char line[600];
    size_t length;
    LogSource log;
} Upscaler;

static bool is_software(const char *card)
{
    static const char *const names[] = { "llvmpipe", "SwiftShader", "softpipe", "Microsoft Basic Render" };

    for (size_t i = 0; i < SDL_arraysize(names); i++)
        if (SDL_strcasestr(card, names[i]))
            return true;
    return false;
}

/* A line of each card as "[0 NVIDIA GeForce RTX 4080]  queueC=2[8]", and complaints. Linux lists
 * its software renderer beside the real ones. */
static void take_line(char *line)
{
    int number;
    char *name = strchr(line, ' '), *end = strstr(line, "]  queueC=");

    if (sscanf(line, "[%d ", &number) == 1 && name && end) {
        *end = 0;
        real_cards += !is_software(name);
        if (!cards++ || !is_software(name))
            SDL_strlcpy(report.card, real_cards > 1 ? "" : name + 1, sizeof report.card);
        log_line(LOG_INFO, "remaster", "graphics card %d: %s", number, name + 1);
    } else if (strstr(line, "failed") || strstr(line, "invalid") || strstr(line, "error") || strstr(line, "unknown")) {
        SDL_strlcpy(said, line, sizeof said);
    }
}

static bool upscaler_start(Upscaler *up, const char *from, const char *to)
{
    char size[16];
    const char *const arguments[] = { program_path, "-i", from, "-o", to, "-m", model_folder, "-n", MODEL_NAME,
                                      "-s", "4", "-t", size, "-f", "png", NULL };
    const SDL_PropertiesID properties = SDL_CreateProperties();

    memset(up, 0, sizeof *up);
    said[0] = 0;
    cards = real_cards = 0;
    SDL_snprintf(size, sizeof size, "%d", tile);
    SDL_SetPointerProperty(properties, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void *)arguments);
    SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
    SDL_SetBooleanProperty(properties, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
#ifdef _WIN32
    SDL_SetBooleanProperty(properties, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);
#endif
    up->process = SDL_CreateProcessWithProperties(properties);
    SDL_DestroyProperties(properties);
    if (!up->process)
        return false;
    up->output = SDL_GetProcessOutput(up->process);
    return true;
}

/* Reads what it says. False once it has ended. */
static bool upscaler_runs(Upscaler *up)
{
    const bool ended = SDL_WaitProcess(up->process, false, NULL);
    char part[2048];
    size_t size;

    while (up->output && (size = SDL_ReadIO(up->output, part, sizeof part)) > 0)
        for (size_t i = 0; i < size; i++) {
            if (part[i] != '\n' && part[i] != '\r') {
                if (up->length + 1 < sizeof up->line)
                    up->line[up->length++] = part[i];
                continue;
            }
            up->line[up->length] = 0;
            /* It counts every picture up to 100 %. */
            if (up->length && !strchr(up->line, '%')) {
                log_printed(&up->log, "upscaler", up->line);
                take_line(up->line);
            }
            up->length = 0;
        }
    return !ended;
}

static void upscaler_end(Upscaler *up)
{
    if (up->process && !SDL_WaitProcess(up->process, false, NULL)) {
        SDL_KillProcess(up->process, true);
        SDL_WaitProcess(up->process, true, NULL);
    }
    SDL_DestroyProcess(up->process);
    up->process = NULL;
}

/* It writes under the last name at once, so only the mark at a file's end tells that it is whole. */
static bool whole_png(const char *path)
{
    static const uint8_t mark[] = { 'I', 'E', 'N', 'D', 0xAE, 0x42, 0x60, 0x82 };
    SDL_IOStream *file = SDL_IOFromFile(path, "rb");
    uint8_t end[sizeof mark];
    bool whole = false;

    if (file) {
        whole = SDL_SeekIO(file, -(Sint64)sizeof end, SDL_IO_SEEK_END) >= 0
                && SDL_ReadIO(file, end, sizeof end) == sizeof end && !memcmp(end, mark, sizeof mark);
        SDL_CloseIO(file);
    }
    return whole;
}

static void work_path(char *path, size_t room, const char *side, int number)
{
    SDL_snprintf(path, room, "%s/%s/%05d.png", work, side, number);
}

static bool empty_work(void)
{
    char path[1300];

    remove_tree(work);
    SDL_snprintf(path, sizeof path, "%s/in", work);
    SDL_CreateDirectory(path);
    SDL_snprintf(path, sizeof path, "%s/out", work);
    return SDL_CreateDirectory(path) || fail(REMASTER_NOT_WRITTEN, SDL_GetError());
}

/* Colours that run into each other, with rings: a driver that computes wrong makes it black,
 * grey or noise. */
static SDL_Surface *test_picture(int number)
{
    SDL_Surface *picture = SDL_CreateSurface(TEST_SIZE, TEST_SIZE, SDL_PIXELFORMAT_RGB24);

    for (int y = 0; picture && y < TEST_SIZE; y++)
        for (int x = 0; x < TEST_SIZE; x++) {
            uint8_t *at = (uint8_t *)picture->pixels + (size_t)picture->pitch * y + 3 * x;
            const double far_out = SDL_sqrt((x - 90.0 - number) * (x - 90.0) + (y - 120.0) * (y - 120.0));

            at[0] = (uint8_t)(x * 255 / TEST_SIZE);
            at[1] = (uint8_t)(127 + 100 * SDL_sin(far_out / 9));
            at[2] = (uint8_t)(255 - y * 255 / TEST_SIZE);
        }
    return picture;
}

/* How far the result, made small again, is from what went in: the mean of a colour, 0 to 255. */
static double difference(const SDL_Surface *small, const char *path)
{
    SDL_Surface *png = SDL_LoadPNG(path), *large = png ? SDL_ConvertSurface(png, SDL_PIXELFORMAT_RGB24) : NULL;
    double sum = 0;

    if (!large || large->w != small->w * UPSCALE || large->h != small->h * UPSCALE)
        sum = -1;
    for (int y = 0; sum >= 0 && y < small->h; y++)
        for (int x = 0; x < small->w * 3; x++) {
            int mean = 0;

            for (int v = 0; v < UPSCALE; v++)
                for (int u = 0; u < UPSCALE; u++)
                    mean += ((uint8_t *)large->pixels)[(size_t)large->pitch * (y * UPSCALE + v)
                                                      + 3 * (x / 3 * UPSCALE + u) + x % 3];
            sum += abs(mean / (UPSCALE * UPSCALE) - ((uint8_t *)small->pixels)[(size_t)small->pitch * y + x]);
        }
    SDL_DestroySurface(png);
    SDL_DestroySurface(large);
    return sum < 0 ? 255 : sum / (3.0 * small->w * small->h);
}

/* What the card computes for a pixel of a tile that is whole. */
static double tile_cost(int size)
{
    const double whole = size + 2.0 * TILE_EDGE;

    return whole * whole / ((double)size * size);
}

/* A card that is busy with one thing for two seconds is stopped, and larger tiles are faster: the
 * largest that takes a quarter of that. The test ran with `tile`. */
static void choose_tile(void)
{
    static const int sizes[] = { 200, 100 };    /* 200 is the upscaler's own choice for a large card */
    const double computed = pixels_a_second * tile_cost(tile);

    for (size_t i = 0; i < SDL_arraysize(sizes); i++)
        if (TILES_AT_ONCE * sizes[i] * sizes[i] * tile_cost(sizes[i]) < 0.5 * computed) {
            tile = sizes[i];
            break;
        }
    pixels_a_second = computed / tile_cost(tile);
}

/* `worst` is how far the worst picture is off, 255 when one is missing. False when it cannot go on. */
static bool run_test(double *worst)
{
    char from[1300], to[1300], path[1400];
    const Uint64 start = SDL_GetTicks();
    Uint64 first = 0, last = 0;
    Upscaler up;
    int seen = 0;
    bool runs = true;

    SDL_SetAtomicInt(&state, REMASTER_TESTING);
    if (!empty_work())
        return false;
    for (int i = 0; i < TEST_PICTURES; i++) {
        SDL_Surface *picture = test_picture(i);
        bool saved;

        work_path(path, sizeof path, "in", i);
        saved = picture && SDL_SavePNG(picture, path);
        SDL_DestroySurface(picture);
        if (!saved)
            return fail(REMASTER_NOT_WRITTEN, SDL_GetError());
    }
    SDL_snprintf(from, sizeof from, "%s/in", work);
    SDL_snprintf(to, sizeof to, "%s/out", work);
    report.card[0] = 0;
    if (!upscaler_start(&up, from, to))
        return fail(REMASTER_ENDED, SDL_GetError());
    while (runs && !stopped() && SDL_GetTicks() - start < TEST_SECONDS * 1000) {
        runs = upscaler_runs(&up);
        for (work_path(path, sizeof path, "out", seen); seen < TEST_PICTURES && whole_png(path);
             work_path(path, sizeof path, "out", ++seen)) {
            last = SDL_GetTicks();
            if (!first)
                first = last;
        }
        SDL_Delay(20);
    }
    upscaler_end(&up);
    if (stopped())
        return fail(REMASTER_ENDED, NULL);
    if (runs)
        return fail(REMASTER_TOO_SLOW, report.card);
    if (!cards)
        return fail(said[0] && !strstr(said, "gpu") && !strstr(said, "vkCreate") ? REMASTER_ENDED : REMASTER_NO_CARD, said);
    if (!real_cards)
        return fail(REMASTER_SOFTWARE_CARD, report.card);
    *worst = seen < TEST_PICTURES ? 255 : 0;
    for (int i = 0; i < seen; i++) {
        SDL_Surface *picture = test_picture(i);

        work_path(path, sizeof path, "out", i);
        *worst = SDL_max(*worst, picture ? difference(picture, path) : 255);
        SDL_DestroySurface(picture);
    }
    pixels_a_second = (TEST_PICTURES - 1.0) * TEST_SIZE * TEST_SIZE / (SDL_max(last - first, 50) / 1000.0);
    log_line(LOG_INFO, "remaster",
             "test on %s with %s, tiles of %d: difference %.1f, %.3f million pixels a second, %d ms",
             report.card[0] ? report.card : "one of several cards", remaster_models[model].name, tile, *worst,
             pixels_a_second / 1e6, (int)(SDL_GetTicks() - start));
    return true;
}

static bool test(void)
{
    enum { TOO_FAR = 20 };
    char text[96];
    double worst;

    tile = TEST_TILE;
    if (!run_test(&worst))
        return false;
    if (worst > TOO_FAR) {
        tile = SMALLEST_TILE;
        if (!run_test(&worst))
            return false;
    }
    if (worst >= 255)
        return fail(REMASTER_ENDED, said);
    if (worst > TOO_FAR) {
        SDL_snprintf(text, sizeof text, "%s, difference %.0f", report.card, worst);
        return fail(REMASTER_WRONG_PICTURE, text);
    }
    choose_tile();
    log_line(LOG_INFO, "remaster", "tiles of %d from here", tile);
    return true;
}

/* Fonts, whose letters the game finds by place, and pages of small print, which an upscaler
 * makes unreadable. The game's own stay. */
static bool stays(const char *name)
{
    return !SDL_strncasecmp(name, "font_", 5) || !SDL_strncasecmp(name, "legal_screen_", 13);
}

/* Light has no detail to find, and in a few pixels an upscaler only invents. */
static bool without_upscaler(const char *name, int width, int height)
{
    return SDL_strcasestr(name, "lightmap") || SDL_max(width, height) <= 16;
}

static void pack_path(char *path, size_t room, const char *name)
{
    SDL_snprintf(path, room, "%s/%s.png", pack_folder, name);
}

/* METHOD_FILE in the pack says how its textures were made and since when. Before method 2 what lies
 * under a hole was painted over, so those with holes are made again. SDL_MAX_TIME for an older pack. */
static SDL_Time method_since(const char *folder)
{
    char path[1400], *text;
    int method = 0;
    long long since = 0;
    bool good;

    SDL_snprintf(path, sizeof path, "%s/" METHOD_FILE, folder);
    text = exists(path) ? SDL_LoadFile(path, NULL) : NULL;
    good = text && sscanf(text, "method %d since %lld", &method, &since) == 2 && method >= METHOD;
    SDL_free(text);
    return good ? (SDL_Time)since : SDL_MAX_TIME;
}

static void write_method(void)
{
    char path[1400], text[80];

    if (!SDL_GetCurrentTime(&made_since))
        return;
    /* Some disks keep the time of a file to two seconds. */
    made_since -= SDL_SECONDS_TO_NS(2);
    SDL_snprintf(path, sizeof path, "%s/" METHOD_FILE, pack_folder);
    SDL_snprintf(text, sizeof text, "method %d since %lld\n", METHOD, (long long)made_since);
    if (!SDL_SaveFile(path, text, strlen(text)))
        log_line(LOG_WARN, "remaster", "cannot write %s: %s", path, SDL_GetError());
}

typedef enum { TEXTURE_GOOD, TEXTURE_MISSING, TEXTURE_OLDER } InPack;

static InPack look_up(const char *folder, SDL_Time since, const char *name, uint32_t width, uint32_t height,
                      const uint32_t *pixels)
{
    char path[1400];
    SDL_PathInfo info;

    if (stays(name))
        return TEXTURE_GOOD;
    SDL_snprintf(path, sizeof path, "%s/%s.png", folder, name);
    if (!SDL_GetPathInfo(path, &info))
        return TEXTURE_MISSING;
    return info.modify_time < since && upscale_has_holes(pixels, (int)width, (int)height) ? TEXTURE_OLDER : TEXTURE_GOOD;
}

int remaster_model_of(const char *pack)
{
    for (int i = 0; i < REMASTER_MODELS; i++)
        if (!strcmp(remaster_pack(i), pack))
            return i;
    return -1;
}

bool remaster_pack_is_older(int which, const char *user_dir)
{
    char folder[1200];

    folder_of_pack(folder, sizeof folder, user_dir, which);
    return exists(folder) && method_since(folder) == SDL_MAX_TIME;
}

typedef struct {
    char folder[1200];
    SDL_Time since;
    SDL_AtomicInt *stop;
    int missing, older;
} Comparison;

static int compare_one(void *data, const char *name, uint32_t width, uint32_t height, uint32_t *pixels)
{
    Comparison *with = data;
    const InPack found = look_up(with->folder, with->since, name, width, height, pixels);

    with->missing += found == TEXTURE_MISSING;
    with->older += found == TEXTURE_OLDER;
    return !SDL_GetAtomicInt(with->stop);
}

bool remaster_compare(int which, const char *user_dir, const char *game_dir, SDL_AtomicInt *stop, int *missing,
                      int *older)
{
    SDL_AtomicInt at = { 0 }, of = { 0 };
    Comparison with = { .stop = stop };

    folder_of_pack(with.folder, sizeof with.folder, user_dir, which);
    with.since = method_since(with.folder);
    if (texture_packs_each(game_dir, compare_one, &with, &at, &of) < 0 || SDL_GetAtomicInt(stop))
        return false;
    *missing = with.missing;
    *older = with.older;
    return true;
}

static int count_one(void *unused, const char *name, uint32_t width, uint32_t height, uint32_t *pixels)
{
    const InPack found = look_up(pack_folder, made_since, name, width, height, pixels);

    (void)unused;
    if (found != TEXTURE_GOOD) {
        again += found == TEXTURE_OLDER;
        item_count++;
        if (!without_upscaler(name, (int)width, (int)height)) {
            const uint32_t margin = SDL_clamp(SDL_min(width, height) / 4, 4, 32);

            item_pixels += (double)(width + 2 * margin) * (height + 2 * margin);
        }
    }
    return !stopped();
}

static bool finish(Item *item, SDL_Surface *large)
{
    SDL_Surface *texture = large ? upscale_after(large, &item->plan) : NULL;
    char path[1400];
    bool saved;

    pack_path(path, sizeof path, item->name);
    saved = texture_save_png(texture, path);
    SDL_DestroySurface(texture);
    free(item->plan.alpha);
    item->plan.alpha = NULL;
    item->waits = false;
    SDL_AddAtomicInt(&done, 1);
    return saved || fail(REMASTER_NOT_WRITTEN, item->name);
}

static int stage_one(void *unused, const char *name, uint32_t width, uint32_t height, uint32_t *pixels)
{
    char path[1400];
    SDL_Surface *picture, *large;
    Item *item;
    bool good;

    (void)unused;
    if (look_up(pack_folder, made_since, name, width, height, pixels) == TEXTURE_GOOD)
        return !stopped();
    if (item_count == item_room) {
        Item *more = realloc(items, sizeof *items * (size_t)(item_room + 512));

        if (!more)
            return fail(REMASTER_NOT_WRITTEN, "memory");
        items = more;
        item_room += 512;
    }
    item = &items[item_count];
    memset(item, 0, sizeof *item);
    SDL_strlcpy(item->name, name, sizeof item->name);
    picture = upscale_before(pixels, (int)width, (int)height, &item->plan);
    if (picture && without_upscaler(name, (int)width, (int)height)) {
        large = upscale_soft(picture);
        good = finish(item, large);
        SDL_DestroySurface(large);
    } else {
        work_path(path, sizeof path, "in", item_count);
        good = picture && SDL_SavePNG(picture, path);
        item->waits = good;
        if (!good)
            fail(REMASTER_NOT_WRITTEN, SDL_GetError());
    }
    SDL_DestroySurface(picture);
    item_count++;
    return good && !stopped();
}

static SDL_EnumerationResult SDLCALL take_result(void *data, const char *folder, const char *name)
{
    const int number = atoi(name);
    int *taken = data;
    char path[1500];
    SDL_Surface *large;
    bool good;

    SDL_snprintf(path, sizeof path, "%s%s", folder, name);
    if (number < 0 || number >= item_count || !items[number].waits || !whole_png(path))
        return SDL_ENUM_CONTINUE;
    large = SDL_LoadPNG(path);
    good = finish(&items[number], large);
    SDL_DestroySurface(large);
    SDL_RemovePath(path);
    /* What is left in there is what a second try has to do. */
    work_path(path, sizeof path, "in", number);
    SDL_RemovePath(path);
    ++*taken;
    return good && !stopped() ? SDL_ENUM_CONTINUE : SDL_ENUM_FAILURE;
}

static int left_over(void)
{
    int count = 0;

    for (int i = 0; i < item_count; i++)
        count += items[i].waits;
    return count;
}

/* One run of the upscaler over what waits. The number of textures it made. */
static int run_upscaler(void)
{
    char from[1300], to[1300];
    const Uint64 start = SDL_GetTicks();
    const int before = SDL_GetAtomicInt(&done), waiting = left_over();
    Uint64 last = start;
    int made = 0;
    Upscaler up;
    bool runs = true;

    SDL_snprintf(from, sizeof from, "%s/in", work);
    SDL_snprintf(to, sizeof to, "%s/out", work);
    if (!upscaler_start(&up, from, to))
        return 0;
    while (runs && SDL_GetAtomicInt(&state) == REMASTER_WORKING && !stopped()) {
        int taken = 0;

        runs = upscaler_runs(&up);
        SDL_EnumerateDirectory(to, take_result, &taken);
        made += taken;
        if (taken)
            last = SDL_GetTicks();
        if (SDL_GetTicks() - last > STILL_SECONDS * 1000) {
            SDL_strlcpy(said, "nothing came for five minutes", sizeof said);
            break;
        }
        /* From what it has done itself, once that says something. */
        if (made >= 20)
            SDL_SetAtomicInt(&seconds, (int)((double)(last - start) / 1000 * (waiting - made) / made));
        SDL_Delay(taken ? 10 : 100);
    }
    upscaler_end(&up);
    log_line(LOG_INFO, "remaster", "%d of %d textures in %d s, %d in the pack this time", made, waiting,
             (int)((SDL_GetTicks() - start) / 1000), before + made);
    return made;
}

static void forget_items(void)
{
    for (int i = 0; i < item_count; i++)
        free(items[i].plan.alpha);
    free(items);
    items = NULL;
    item_count = item_room = 0;
}

static int SDLCALL get_ready(void *unused)
{
    SDL_AtomicInt at = { 0 }, of = { 0 };
    const Sint64 room = free_space(tools);

    (void)unused;
    if (room >= 0 && room < room_needed)
        return fail(REMASTER_NO_SPACE, NULL);
    if (!get_all() || !test())
        return 0;
    item_count = 0;
    item_pixels = 0;
    again = 0;
    made_since = method_since(pack_folder);
    if (texture_packs_each(game_folder, count_one, NULL, &at, &of) < 0)
        return fail(REMASTER_NO_DISC, game_folder);
    if (stopped())
        return fail(REMASTER_ENDED, NULL);
    SDL_SetAtomicInt(&done, 0);
    SDL_SetAtomicInt(&all, item_count);
    log_line(LOG_INFO, "remaster", "%d textures to make, %d of them once more", item_count, again);
    /* Reading, cutting and writing take their part as well. */
    SDL_SetAtomicInt(&seconds, (int)(item_pixels / pixels_a_second + item_count * 0.08));
    item_count = 0;
    remove_tree(work);
    SDL_SetAtomicInt(&state, REMASTER_READY);
    return 1;
}

static int SDLCALL make_pack(void *unused)
{
    SDL_AtomicInt at = { 0 }, of = { 0 };
    int made = 1;

    (void)unused;
    if (!empty_work())
        return 0;
    SDL_CreateDirectory(pack_folder);
    made_since = method_since(pack_folder);
    if (made_since == SDL_MAX_TIME)
        write_method();
    if (texture_packs_each(game_folder, stage_one, NULL, &at, &of) < 0)
        fail(REMASTER_NO_DISC, game_folder);
    /* Once more for what is left when it ended early, as long as that brings something. */
    while (SDL_GetAtomicInt(&state) == REMASTER_WORKING && !stopped() && left_over() && made)
        made = run_upscaler();
    if (SDL_GetAtomicInt(&state) == REMASTER_WORKING) {
        if (stopped() || left_over())
            fail(REMASTER_ENDED, said);
        else {
            log_line(LOG_INFO, "remaster", "the pack %s is complete", remaster_pack(model));
            SDL_SetAtomicInt(&state, REMASTER_DONE);
        }
    }
    forget_items();
    remove_tree(work);
    return 0;
}

bool remaster_working(void)
{
    const RemasterState now = (RemasterState)SDL_GetAtomicInt(&state);

    return (now >= REMASTER_LOADING && now <= REMASTER_TESTING) || now == REMASTER_WORKING;
}

RemasterState remaster_state(RemasterReport *out)
{
    const RemasterState now = (RemasterState)SDL_GetAtomicInt(&state);

    if (thread && !remaster_working()) {
        SDL_WaitThread(thread, NULL);
        thread = NULL;
    }
    if (out) {
        if (!remaster_working())
            *out = report;
        out->done = SDL_GetAtomicInt(&done);
        out->all = SDL_GetAtomicInt(&all);
        out->seconds = SDL_GetAtomicInt(&seconds);
    }
    return now;
}

static void in_background(SDL_ThreadFunction what, RemasterState now)
{
    SDL_SetAtomicInt(&cancelled, 0);
    SDL_SetAtomicInt(&state, now);
    thread = SDL_CreateThread(what, "remaster", NULL);
    if (!thread)
        fail(REMASTER_ENDED, SDL_GetError());
}

void remaster_test(int which, const char *user_dir, const char *game_dir)
{
    if (remaster_working())
        return;
    remaster_state(NULL);
    SDL_SetAtomicInt(&done, 0);
    SDL_SetAtomicInt(&all, remaster_missing(which, user_dir));
    SDL_SetAtomicInt(&seconds, -1);
    memset(&report, 0, sizeof report);
    SDL_strlcpy(game_folder, game_dir, sizeof game_folder);
    SDL_CreateDirectory(tools);
    in_background(get_ready, SDL_GetAtomicInt(&all) ? REMASTER_LOADING : REMASTER_TESTING);
}

void remaster_start(void)
{
    if (remaster_state(NULL) == REMASTER_READY)
        in_background(make_pack, REMASTER_WORKING);
}

void remaster_cancel(void)
{
    SDL_SetAtomicInt(&cancelled, 1);
}

void remaster_forget(void)
{
    if (!remaster_working()) {
        remaster_state(NULL);
        SDL_SetAtomicInt(&state, REMASTER_IDLE);
    }
}

void remaster_close(void)
{
    remaster_cancel();
    if (thread)
        SDL_WaitThread(thread, NULL);
    thread = NULL;
}
