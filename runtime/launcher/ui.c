#include "ui.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "stb_truetype.h"

#ifdef _WIN32
#include <windows.h>
#endif

#include "../gpu/shader_compiler.h"
#include "../icon.h"
#include "../log.h"
#include "fonts.h"

#define PI 3.14159265f

/* Quotes, ellipsis, euro sign and bullet, beside Latin-1. */
static const int extras[] = { 0x2018, 0x2019, 0x201A, 0x201C, 0x201D, 0x201E, 0x2026, 0x20AC, 0x2022 };
enum { ASCII = 95, LATIN = 96, EXTRAS = sizeof extras / sizeof *extras, GLYPHS = ASCII + LATIN + EXTRAS };

typedef struct {
    const unsigned char *file;
    float size;
    stbtt_fontinfo info;
    float ascent, line;         /* screen pixels */
    stbtt_packedchar glyphs[GLYPHS];
} Font;

static Font fonts[FONT_COUNT] = {
    [FONT_TEXT] = { font_hand, 29 },
    [FONT_SMALL] = { font_hand, 26 },
    [FONT_NOTE] = { font_hand, 34 },
    [FONT_STEP] = { font_hand, 44 },
    [FONT_ENTRY] = { font_heading, 34 },
    [FONT_TAB] = { font_heading, 36 },
    [FONT_HEAD] = { font_heading, 44 },
    [FONT_PLAY] = { font_heading, 75 },
};

static const SDL_FColor inks[INK_COUNT] = {
    [INK] = { 0.141f, 0.078f, 0.039f, 1 },
    [INK_PENCIL] = { 0.205f, 0.125f, 0.058f, 1 },
    [INK_RED] = { 0.627f, 0.118f, 0.039f, 1 },
    [INK_FADED] = { 0.141f, 0.078f, 0.039f, 0.42f },
    [INK_BLUE] = { 0.031f, 0.043f, 0.188f, 1 },
    [INK_WHITE] = { 0.918f, 0.875f, 0.776f, 1 },
    [INK_THIN] = { 0.149f, 0.086f, 0.043f, 0.78f },
    [INK_PAINT] = { 0.690f, 0.110f, 0.024f, 1 },
    [INK_RING] = { 0.761f, 0.122f, 0.031f, 1 },
    [INK_STAMP_RED] = { 0.86f, 0.16f, 0.13f, 1 },
    [INK_STAMP_BLUE] = { 0.15f, 0.29f, 0.70f, 1 },
    [INK_STAMP_GREEN] = { 0.10f, 0.47f, 0.32f, 1 },
    [INK_STAMP_VIOLET] = { 0.53f, 0.20f, 0.59f, 1 },
    [INK_CREAM] = { 0.97f, 0.90f, 0.74f, 1 },
    [INK_CREAM_FADED] = { 0.97f, 0.90f, 0.74f, 0.40f },
    [INK_AMBER] = { 1, 0.76f, 0.30f, 1 },
    [INK_BURNT] = { 0.05f, 0.022f, 0.008f, 0.80f },
};

/* How something comes onto what is there: over it, as ink into paper, or as light. All colours are
 * multiplied by their alpha before. */
typedef enum { OVER, INTO, LIGHT, BLENDS } Blend;
static const SDL_BlendMode blends[BLENDS] = {
    SDL_BLENDMODE_BLEND_PREMULTIPLIED, SDL_BLENDMODE_MUL, SDL_BLENDMODE_ADD_PREMULTIPLIED
};

static SDL_Window *window;
static SDL_Renderer *renderer;
static SDL_GPUDevice *device;
static SDL_Texture *atlas;
static int atlas_size;
/* In the last rows of the atlas everything is solid: what has no picture is drawn from there, together with
 * the letters around it. */
enum { SOLID_ROWS = 4 };
static SDL_FPoint solid_at;
static float scale, left, top;
static SDL_Cursor *hand, *arrow;
static bool calm, resting;

static struct {
    float x, y, down_x, down_y, up_x, up_y;
    bool held, released, taken;
    SDL_Keycode keys[16];
    int key_count;
    unsigned wishes;            /* a bit for each UiWish */
    int wheel;
    float travel;               /* of the mouse in one go */
    Uint64 moved;
    bool used;
    char wanted[256];           /* the label a test script looks for */
} input;

#ifdef __ANDROID__
/* The one finger that counts. What it touches is lit while it is there and taken when it lets go; once it moves
 * it swipes and takes nothing. */
static struct {
    SDL_FingerID id;
    float x, y, from_x, from_y, rolled;
    bool down, swipes, gone;
} touch_now;
#endif

/* Where an entry was drawn on the stage, for the way from one to the next. */
typedef struct {
    SDL_FRect at;
    bool disabled, sideways;    /* `sideways`: has a use of its own for Left and Right */
    char label[80];
} Seen;

enum { MOST_ENTRIES = 64 };

/* Entries count in the order they are drawn. The ring around the focused one comes with
 * the keyboard or a controller and goes with the mouse. */
static struct {
    int focus, activated, count, last_count;
    bool shown, pointed, disabled;
    bool again;                 /* shown again on the next page */
    bool covered;               /* the pointer is on a paper that lies on the things */
    TableThing start, opened;   /* where the focus goes once it is drawn, and what was chosen last */
    ButtonStyle controller;     /* BUTTONS_2001 while none is in use */
    Seen seen[MOST_ENTRIES];
} entries = { .opened = THING_PLAY };

static struct {
    float now, step;            /* seconds since the start, and since the last frame */
    TableThing thing, last_thing;
    float glow;
    float mouse_x, mouse_y;     /* follows the pointer a little late */
    float card, telegram;       /* from 0, away, to 1 */
    float risen, rest;          /* from the table, 0, to the grove, 1, and how long it still waits before that */
    bool card_used, telegram_used, moving, steady, there;
    const float (*papers)[8];   /* where they are in the picture of a film, or NULL */
} motion;

/* What the scene was drawn with last. */
static SceneState scene;

static char shot_path[1024];

enum { MAX_VERTICES = 6000, MAX_INDICES = 12000 };
static SDL_Vertex vertices[MAX_VERTICES];
static int indices[MAX_INDICES];
static int vertex_count, index_count;
static SDL_Texture *batch_texture;
static Blend batch_blend;

static void flush(void)
{
    if (index_count) {
        SDL_SetTextureBlendMode(batch_texture, blends[batch_blend]);
        SDL_RenderGeometry(renderer, batch_texture, vertices, vertex_count, indices, index_count);
    }
    vertex_count = index_count = 0;
}

static void need(SDL_Texture *texture, Blend blend, int more_vertices, int more_indices)
{
    if (texture != batch_texture || blend != batch_blend || vertex_count + more_vertices > MAX_VERTICES
        || index_count + more_indices > MAX_INDICES)
        flush();
    batch_texture = texture;
    batch_blend = blend;
}

static SDL_FColor of_alpha(SDL_FColor colour, float alpha)
{
    alpha *= colour.a;
    return (SDL_FColor){ colour.r * alpha, colour.g * alpha, colour.b * alpha, alpha };
}

/* The surface that is written on: from its own pixels to those of the stage, and back. */
typedef struct {
    float to[9], back[9];
    bool level;                 /* neither turned nor in perspective */
} Surface;

static const Surface stage = { { 1, 0, 0, 0, 1, 0, 0, 0, 1 }, { 1, 0, 0, 0, 1, 0, 0, 0, 1 }, true };
static Surface surface;


static void through(const float m[9], float x, float y, float *out_x, float *out_y)
{
    const float w = m[6] * x + m[7] * y + m[8];

    *out_x = (m[0] * x + m[1] * y + m[2]) / w;
    *out_y = (m[3] * x + m[4] * y + m[5]) / w;
}

static void invert(const float m[9], float out[9])
{
    const float a = m[4] * m[8] - m[5] * m[7], b = m[5] * m[6] - m[3] * m[8], c = m[3] * m[7] - m[4] * m[6];
    const float whole = m[0] * a + m[1] * b + m[2] * c;
    const float parts[9] = {
        a, m[2] * m[7] - m[1] * m[8], m[1] * m[5] - m[2] * m[4], b, m[0] * m[8] - m[2] * m[6], m[2] * m[3] - m[0] * m[5],
        c, m[1] * m[6] - m[0] * m[7], m[0] * m[4] - m[1] * m[3]
    };

    for (int i = 0; i < 9; i++)
        out[i] = parts[i] / whole;
}

/* What follows goes through `m` before it goes through the surface that is chosen. */
static void put_on_surface(const float m[9])
{
    float both[9];

    for (int row = 0; row < 3; row++)
        for (int k = 0; k < 3; k++)
            both[3 * row + k] = surface.to[3 * row] * m[k] + surface.to[3 * row + 1] * m[3 + k] + surface.to[3 * row + 2] * m[6 + k];
    memcpy(surface.to, both, sizeof both);
    invert(surface.to, surface.back);
}

void ui_flat(void)
{
    surface = stage;
}

static void lay_on(const float c[8], float w, float h)
{
    const float dx1 = c[2] - c[4], dx2 = c[6] - c[4], dy1 = c[3] - c[5], dy2 = c[7] - c[5];
    const float sx = c[0] - c[2] + c[4] - c[6], sy = c[1] - c[3] + c[5] - c[7], whole = dx1 * dy2 - dx2 * dy1;
    const float g = (sx * dy2 - dx2 * sy) / whole, k = (dx1 * sy - sx * dy1) / whole;
    const float m[9] = {
        (c[2] - c[0] + g * c[2]) / w, (c[6] - c[0] + k * c[6]) / h, c[0],
        (c[3] - c[1] + g * c[3]) / w, (c[7] - c[1] + k * c[7]) / h, c[1], g / w, k / h, 1
    };

    put_on_surface(m);
    surface.level = false;
}

bool ui_paper(TablePaper paper, float w, float h)
{
    const float *corners = (motion.papers ? motion.papers : dive_papers[0])[paper];
    float moved[8];

    surface = stage;
    if ((!corners[0] && !corners[1]) || scene.place == PLACE_GROVE)
        return false;
    for (int i = 0; i < 8; i += 2) {
        const SDL_FPoint shift = motion.papers ? (SDL_FPoint){ 0, 0 } : scene_shift(&scene, corners[i], corners[i + 1]);

        moved[i] = corners[i] + shift.x;
        moved[i + 1] = corners[i + 1] + shift.y;
    }
    lay_on(moved, w, h);
    return true;
}

bool ui_beside(TablePaper paper)
{
    float back[9];

    surface = stage;
    if (!motion.papers && !scene.sway && scene.place == PLACE_TABLE)
        return true;
    lay_on(dive_papers[0][paper], 1, 1);
    memcpy(back, surface.back, sizeof back);
    if (!ui_paper(paper, 1, 1))
        return false;
    put_on_surface(back);
    return true;
}

void ui_between(const float corners[8], float w, float h)
{
    surface = stage;
    lay_on(corners, w, h);
}

void ui_slip(float x, float y, float degrees, float size)
{
    const float c = cosf(degrees * PI / 180) * size, s = sinf(degrees * PI / 180) * size;
    const float m[9] = { c, -s, x, s, c, y, 0, 0, 1 };

    put_on_surface(m);
    surface.level &= degrees == 0 && size == 1;
}

SDL_FPoint ui_shift(float x, float y)
{
    return scene_shift(&scene, x, y);
}

SDL_FPoint ui_on_stage(float x, float y)
{
    SDL_FPoint out;

    through(surface.to, x, y, &out.x, &out.y);
    return out;
}

void ui_near(float x, float y)
{
    const SDL_FPoint shift = ui_shift(x, y);

    surface = stage;
    if (shift.x || shift.y)
        ui_slip(shift.x, shift.y, 0, 1);
}

/* From the surface to pixels of the window. */
static SDL_FPoint on_screen(float x, float y)
{
    SDL_FPoint out;

    through(surface.to, x, y, &out.x, &out.y);
    out.x = left + out.x * scale;
    out.y = top + out.y * scale;
    return out;
}

static void quad(int a, int b, int c, int d)
{
    const int corners[6] = { a, b, c, b, d, c };

    for (int i = 0; i < 6; i++)
        indices[index_count++] = corners[i];
}

/* From 0 to 1, the same for the same place. */
static float speck(int x, int y, int seed)
{
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)seed * 2246822519u;

    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) & 0xFFFF) / 65535.0f;
}

static float smooth(float t)
{
    return t * t * (3 - 2 * t);
}

static float noise(float x, float y, int seed)
{
    const int ix = (int)floorf(x), iy = (int)floorf(y);
    const float u = smooth(x - ix), v = smooth(y - iy);
    const float above = speck(ix, iy, seed) * (1 - u) + speck(ix + 1, iy, seed) * u;
    const float below = speck(ix, iy + 1, seed) * (1 - u) + speck(ix + 1, iy + 1, seed) * u;

    return above * (1 - v) + below * v;
}

static bool pack_fonts(void)
{
    for (int size = 1024; size <= 8192; size *= 2) {
        unsigned char *alpha = calloc((size_t)size, (size_t)size), *pixels;
        stbtt_pack_context pack;
        bool fits = true;

        if (!alpha || !stbtt_PackBegin(&pack, alpha, size, size - SOLID_ROWS, 0, 1, NULL)) {
            free(alpha);
            return false;
        }
        for (int i = 0; i < FONT_COUNT && fits; i++) {
            Font *font = &fonts[i];
            const float size_px = font->size * scale;
            int ascent, descent, gap;
            float k;

            stbtt_InitFont(&font->info, font->file, stbtt_GetFontOffsetForIndex(font->file, 0));
            k = stbtt_ScaleForMappingEmToPixels(&font->info, size_px);
            stbtt_GetFontVMetrics(&font->info, &ascent, &descent, &gap);
            font->ascent = ascent * k;
            font->line = (ascent - descent + gap) * k;
            stbtt_PackSetOversampling(&pack, size_px < 40 ? 2 : 1, 1);

            stbtt_pack_range ranges[3] = {
                { .font_size = STBTT_POINT_SIZE(size_px), .first_unicode_codepoint_in_range = 32,
                  .num_chars = ASCII, .chardata_for_range = font->glyphs },
                { .font_size = STBTT_POINT_SIZE(size_px), .first_unicode_codepoint_in_range = 160,
                  .num_chars = LATIN, .chardata_for_range = font->glyphs + ASCII },
                { .font_size = STBTT_POINT_SIZE(size_px), .array_of_unicode_codepoints = (int *)extras,
                  .num_chars = EXTRAS, .chardata_for_range = font->glyphs + ASCII + LATIN },
            };
            fits = stbtt_PackFontRanges(&pack, font->file, 0, ranges, 3);
        }
        stbtt_PackEnd(&pack);
        memset(alpha + (size_t)size * (size - SOLID_ROWS), 255, (size_t)size * SOLID_ROWS);
        pixels = fits ? malloc((size_t)size * size * 4) : NULL;
        if (pixels) {
            for (size_t i = 0; i < (size_t)size * size; i++)
                memset(pixels + 4 * i, alpha[i], 4);
            SDL_DestroyTexture(atlas);
            atlas = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, size, size);
            if (atlas) {
                SDL_UpdateTexture(atlas, NULL, pixels, size * 4);
                SDL_SetTextureScaleMode(atlas, SDL_SCALEMODE_LINEAR);
            }
            atlas_size = size;
            solid_at = (SDL_FPoint){ 0.5f, 1 - SOLID_ROWS / 2.0f / (float)size };
            free(pixels);
        }
        free(alpha);
        if (fits)
            return atlas != NULL;
    }
    return false;
}

static bool fit_window(void)
{
    int width, height;
    float wanted;

    SDL_GetWindowSizeInPixels(window, &width, &height);
    if (width <= 0 || height <= 0)
        return true;
    wanted = SDL_min((float)width / STAGE_W, (float)height / STAGE_H);
    left = floorf((width - STAGE_W * wanted) / 2);
    top = floorf((height - STAGE_H * wanted) / 2);
    if (wanted == scale && atlas)
        return true;
    scale = wanted;
    return pack_fonts();
}

/* A driver that only pretends to be a graphics card is slower than our own still picture. */
static bool is_software(const char *card)
{
    static const char *const names[] = { "llvmpipe", "lavapipe", "SwiftShader", "Basic Render" };

    for (size_t i = 0; i < SDL_arraysize(names); i++)
        if (SDL_strcasestr(card, names[i]))
            return true;
    return false;
}

static bool open_on_card(const char *driver)
{
    SDL_GPUShaderFormat formats = shader_formats();
    const char *card;

#ifdef _WIN32
    formats |= SDL_GPU_SHADERFORMAT_DXIL;       /* SDL's own shaders for Direct3D 12 */
#endif
    device = SDL_CreateGPUDevice(formats, false, driver);
    if (!device)
        return false;
    card = SDL_GetStringProperty(SDL_GetGPUDeviceProperties(device), SDL_PROP_GPU_DEVICE_NAME_STRING, "unknown card");
    renderer = is_software(card) ? NULL : SDL_CreateGPURenderer(device, window);
    if (renderer && scene_open(renderer, device) && scene_moves()) {
        log_line(LOG_INFO, "launcher", "drawing with %s, %s", SDL_GetGPUDeviceDriver(device), card);
        return true;
    }
    log_line(LOG_INFO, "launcher", "not drawing with %s, %s: %s", SDL_GetGPUDeviceDriver(device), card, SDL_GetError());
    scene_close();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyGPUDevice(device);
    renderer = NULL;
    device = NULL;
    return false;
}

static bool open_renderer(const char *driver)
{
    /* Vulkan first, as for the game. */
    if (!SDL_GetHint(SDL_HINT_RENDER_DRIVER)
        && (open_on_card(driver ? driver : "vulkan") || (SDL_strcmp(driver ? driver : "", "") && open_on_card("vulkan"))
            || open_on_card(NULL)))
        return true;
    renderer = SDL_CreateRenderer(window, SDL_GetHint(SDL_HINT_RENDER_DRIVER) ? NULL : SDL_SOFTWARE_RENDERER);
    if (!renderer || !scene_open(renderer, NULL))
        return false;
    log_line(LOG_INFO, "launcher", "drawing without a graphics card");
    return true;
}

bool ui_open(const char *title, const char *driver)
{
    float density, width;
    SDL_Rect room;

    if (!SDL_Init(SDL_INIT_VIDEO))
        return false;
    density = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
    if (density <= 0)
        density = 1;
    width = 1280 * density;
    /* Room for the title bar too, so that all of it stays on a small screen. */
    if (SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &room) && room.w > 0 && room.h > 0)
        width = SDL_min(SDL_max(width, 0.68f * room.w), SDL_min(0.96f * room.w, (room.h - 40 * density) * STAGE_W / STAGE_H));
    window = SDL_CreateWindow(title, (int)width, (int)(width * STAGE_H / STAGE_W),
#ifdef __ANDROID__
                              SDL_WINDOW_FULLSCREEN |
#endif
                              SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN);
    if (!window)
        return false;
    icon_launcher(window);
#ifdef _WIN32
    {
        BOOL animated = TRUE;

        SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animated, 0);
        calm = !animated;
    }
#endif
    if (!open_renderer(driver))
        return false;
    SDL_SetRenderVSync(renderer, 1);
    hand = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_POINTER);
    arrow = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_DEFAULT);
    input.x = input.y = -1;
    motion.mouse_x = STAGE_W / 2.0f;
    motion.mouse_y = STAGE_H / 2.0f;
    entries.focus = entries.activated = -1;
    ui_flat();
    if (!fit_window())
        return false;
    /* As for the game's window: a test does everything but show it. */
    if (!SDL_getenv("FE_HIDE_WINDOW"))
        SDL_ShowWindow(window);
    return true;
}

void ui_close(void)
{
    SDL_DestroyCursor(hand);
    SDL_DestroyCursor(arrow);
    scene_close();
    SDL_DestroyTexture(atlas);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    if (device)
        SDL_DestroyGPUDevice(device);
    hand = arrow = NULL;
    renderer = NULL;
    device = NULL;
    window = NULL;
    atlas = NULL;
    scale = 0;
}

void ui_rest(void)
{
    if (!resting) {
        scene_close();
#ifdef __ANDROID__
        /* SDL frees them only with the next pictures, and there are none until we are back. */
        if (device)
            SDL_WaitForGPUIdle(device);
#endif
    }
    resting = true;
}

void ui_wake(void)
{
    if (resting && !scene_open(renderer, device))
        log_line(LOG_ERROR, "launcher", "the table is gone: %s", SDL_GetError());
    resting = false;
}

SDL_Window *ui_window(void)
{
    return window;
}

bool ui_moves(void)
{
    return scene_moves() && !calm;
}

void ui_calm(bool on)
{
    calm = on;
}

static void to_stage(float x, float y, float *out_x, float *out_y)
{
    const float density = SDL_GetWindowPixelDensity(window);

    *out_x = (x * density - left) / scale;
    *out_y = (y * density - top) / scale;
}

/* The pointer is out of the way until the mouse moves again. True when something was marked before. */
static bool mark(void)
{
    const bool before = entries.shown;

    entries.shown = true;
    input.x = input.y = -1;
    input.travel = 0;
    SDL_HideCursor();
    return before;
}

static void take_mouse(void)
{
    entries.shown = entries.again = false;
    entries.controller = BUTTONS_2001;
    input.used = true;
    SDL_ShowCursor();
}

static void move_focus(int step)
{
    if (!entries.last_count)
        return;
    entries.start = THING_NONE;
    if (entries.focus < 0) {
        entries.focus = step > 0 ? 0 : entries.last_count - 1;
        mark();
    } else if (mark()) {
        for (int i = 0; i < entries.last_count; i++) {
            entries.focus = (entries.focus + step + entries.last_count) % entries.last_count;
            if (!entries.seen[entries.focus].disabled)
                break;
        }
    }
}

static void push_key(SDL_Keycode key)
{
    if (input.key_count < (int)SDL_arraysize(input.keys))
        input.keys[input.key_count++] = key;
}

/* The nearest one in this direction, where what lies aside counts more than what lies ahead. */
static int entry_towards(const Seen *from, int x, int y)
{
    float best = 0;
    int found = -1;

    for (int i = 0; i < entries.last_count; i++) {
        const Seen *to = &entries.seen[i];
        const float dx = to->at.x + to->at.w / 2 - from->at.x - from->at.w / 2;
        const float dy = to->at.y + to->at.h / 2 - from->at.y - from->at.h / 2;
        const float ahead = dx * x + dy * y, aside = fabsf(x ? dy : dx);
        const float gap = SDL_max(aside - (x ? to->at.h + from->at.h : to->at.w + from->at.w) / 2, 0.0f);
        const float cost = ahead + 2 * gap + aside / 2;

        if (to == from || to->disabled || ahead < 8 || (gap > 0 && aside > 1.2f * ahead) || (found >= 0 && cost >= best))
            continue;
        best = cost;
        found = i;
    }
    return found;
}

void ui_go(int x, int y, bool held)
{
    const Seen *from;
    int to;

    if (!mark() || (!x && !y) || !entries.last_count)
        return;
    if (entries.focus < 0) {
        entries.focus = 0;
        return;
    }
    from = &entries.seen[entries.focus];
    if (x && from->sideways) {
        if (!held)
            push_key(x < 0 ? SDLK_LEFT : SDLK_RIGHT);
        return;
    }
    to = entry_towards(from, x, y);
    if (to >= 0)
        entries.focus = to;
}

void ui_press(void)
{
    if (mark() && entries.focus >= 0)
        entries.activated = entries.focus;
}

void ui_unmark(void)
{
    entries.again = entries.shown;
    entries.shown = false;
}

const char *ui_marked(void)
{
    return entries.shown && entries.focus >= 0 && entries.focus < entries.last_count ? entries.seen[entries.focus].label : "";
}

void ui_controller(ButtonStyle style)
{
    entries.controller = style;
}

bool ui_untouched(void)
{
    return !input.used;
}

void ui_ask(UiWish wish)
{
    input.wishes |= 1u << wish;
}

bool ui_asked(UiWish wish)
{
    return input.wishes & 1u << wish;
}

static void take_key(const SDL_KeyboardEvent *key)
{
    input.used = true;
    entries.controller = BUTTONS_2001;
    switch (key->key) {
    case SDLK_TAB:
        move_focus(key->mod & SDL_KMOD_SHIFT ? -1 : 1);
        return;
    case SDLK_LEFT:
    case SDLK_RIGHT:
        ui_go(key->key == SDLK_LEFT ? -1 : 1, 0, false);
        return;
    case SDLK_UP:
    case SDLK_DOWN:
        ui_go(0, key->key == SDLK_UP ? -1 : 1, false);
        return;
    case SDLK_PAGEUP:
    case SDLK_PAGEDOWN:
        ui_ask(key->key == SDLK_PAGEUP ? UI_BEFORE : UI_AFTER);
        return;
    case SDLK_ESCAPE:
    case SDLK_AC_BACK:
        ui_ask(UI_BACK);
        break;
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
    case SDLK_SPACE:
        if (entries.shown && entries.focus >= 0) {
            entries.activated = entries.focus;
            return;
        }
        break;
    default:
        break;
    }
    push_key(key->key);
}

#ifdef __ANDROID__
static void take_finger(const SDL_TouchFingerEvent *finger)
{
    enum { MOVES = 30, ROW = 64, PAGE_WIDE = 260 };
    int width, height;
    float x, y;

    SDL_GetWindowSize(window, &width, &height);
    to_stage(finger->x * (float)width, finger->y * (float)height, &x, &y);
    if (finger->type == SDL_EVENT_FINGER_DOWN && !touch_now.down) {
        SDL_zero(touch_now);
        touch_now.id = finger->fingerID;
        touch_now.down = input.held = input.used = true;
        touch_now.from_x = touch_now.x = input.x = input.down_x = x;
        touch_now.from_y = touch_now.y = input.y = input.down_y = y;
        entries.shown = entries.again = false;
        entries.controller = BUTTONS_2001;
        return;
    }
    if (!touch_now.down || finger->fingerID != touch_now.id)
        return;
    if (!touch_now.swipes && hypotf(x - touch_now.from_x, y - touch_now.from_y) > MOVES) {
        touch_now.swipes = true;
        input.held = false;
        input.x = input.y = input.down_x = input.down_y = -1;
    }
    if (touch_now.swipes) {
        /* A long list goes along with the finger. */
        touch_now.rolled += y - touch_now.y;
        input.wheel += (int)(touch_now.rolled / ROW);
        touch_now.rolled -= (float)((int)(touch_now.rolled / ROW) * ROW);
    }
    touch_now.x = x;
    touch_now.y = y;
    if (finger->type == SDL_EVENT_FINGER_MOTION)
        return;
    touch_now.down = input.held = false;
    touch_now.gone = true;
    if (finger->type == SDL_EVENT_FINGER_CANCELED)
        return;
    if (!touch_now.swipes) {
        input.up_x = input.x;
        input.up_y = input.y;
        input.released = true;
    } else if (fabsf(x - touch_now.from_x) > PAGE_WIDE && fabsf(x - touch_now.from_x) > 2 * fabsf(y - touch_now.from_y)) {
        ui_ask(x < touch_now.from_x ? UI_AFTER : UI_BEFORE);
    }
}
#endif

void ui_event(const SDL_Event *event)
{
    enum { JITTER = 12 };       /* a table that is bumped into moves the mouse too */

    switch (event->type) {
#ifdef __ANDROID__
    case SDL_EVENT_FINGER_DOWN:
    case SDL_EVENT_FINGER_MOTION:
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED:
        take_finger(&event->tfinger);
        break;
#endif
    case SDL_EVENT_MOUSE_MOTION:
        if (event->motion.timestamp - input.moved > SDL_NS_PER_SECOND / 2)
            input.travel = 0;
        input.moved = event->motion.timestamp;
        input.travel += fabsf(event->motion.xrel) + fabsf(event->motion.yrel);
        if (entries.shown && input.travel < JITTER)
            break;
        if (input.travel >= JITTER)
            take_mouse();
        to_stage(event->motion.x, event->motion.y, &input.x, &input.y);
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        if (event->button.button == SDL_BUTTON_LEFT) {
            to_stage(event->button.x, event->button.y, &input.down_x, &input.down_y);
            input.x = input.down_x;
            input.y = input.down_y;
            input.held = true;
            take_mouse();
        }
        break;
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (event->button.button == SDL_BUTTON_LEFT && input.held) {
            to_stage(event->button.x, event->button.y, &input.up_x, &input.up_y);
            input.held = false;
            input.released = true;
        }
        break;
    case SDL_EVENT_MOUSE_WHEEL:
        input.wheel += (event->wheel.y > 0) - (event->wheel.y < 0);
        break;
    case SDL_EVENT_WINDOW_MOUSE_LEAVE:
        input.x = input.y = -1;
        break;
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
    case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
        fit_window();
        break;
    case SDL_EVENT_KEY_DOWN:
        take_key(&event->key);
        break;
    default:
        break;
    }
}

bool ui_key(SDL_Keycode key)
{
    for (int i = 0; i < input.key_count; i++)
        if (input.keys[i] == key)
            return true;
    return false;
}

void ui_point(float x, float y)
{
    take_mouse();
    input.x = x;
    input.y = y;
}

void ui_click(float x, float y)
{
    input.x = input.down_x = input.up_x = x;
    input.y = input.down_y = input.up_y = y;
    input.released = true;
    take_mouse();
}

void ui_choose(const char *label)
{
    SDL_strlcpy(input.wanted, label, sizeof input.wanted);
}

bool ui_choosing(void)
{
    return input.wanted[0];
}

void ui_shot(const char *path)
{
    SDL_strlcpy(shot_path, path, sizeof shot_path);
}

void ui_disabled(bool on)
{
    entries.disabled = on;
}

void ui_new_page(TableThing start)
{
    entries.shown |= entries.again;
    entries.again = false;
    entries.focus = entries.shown && start == THING_NONE ? 0 : -1;
    entries.activated = -1;
    entries.start = start;
}

void ui_start_at(int entry)
{
    entries.focus = entry;
}

int ui_wheel(void)
{
    return input.wheel;
}

TableThing ui_opened(void)
{
    return entries.opened;
}

void ui_forget_entries(void)
{
    entries.count = 0;
}

/* Away from what is gone or does nothing. True when the mark moved. */
static bool settle_focus(void)
{
    const int before = entries.focus;

    if (!entries.count)
        return false;
    /* A thing that is not on this page. */
    entries.start = THING_NONE;
    entries.focus = SDL_min(entries.focus, entries.count - 1);
    if (!entries.shown || (entries.focus >= 0 && !entries.seen[entries.focus].disabled))
        return false;
    for (int i = 0; i < entries.count; i++)
        if (!entries.seen[i].disabled) {
            entries.focus = i;
            break;
        }
    return entries.focus != before;
}

/* A part of the way towards the goal, all of it when nothing may take time. */
static float towards(float value, float goal, float speed)
{
    const float next = calm ? goal : value + (goal - value) * (1 - expf(-motion.step * speed));

    if (fabsf(goal - next) < 0.002f)
        return goal;
    motion.moving = true;
    return next;
}

static void passed(float *value, bool on, float seconds)
{
    const float goal = on ? 1.0f : 0.0f, step = calm ? 1 : motion.step / seconds;

    if (*value == goal)
        return;
    motion.moving = true;
    *value = on ? SDL_min(1.0f, *value + step) : SDL_max(0.0f, *value - step);
}

/* The way between the table and the grove. Before it the picture comes to rest, as the film's first one is,
 * and what hangs in the grove gets the time to leave. */
static void go_to(ScenePlace place)
{
    static const float seconds = 0.52f, rests[PLACES] = { 0.10f, 0.24f };
    const float goal = place == PLACE_GROVE ? 1.0f : 0.0f;

    motion.there = motion.risen == goal || calm || !scene_moves();
    if (motion.there) {
        motion.risen = goal;
        motion.rest = rests[place];
        return;
    }
    motion.moving = true;
    motion.rest -= motion.step;
    if (motion.rest <= 0)
        motion.risen = goal ? SDL_min(1.0f, motion.risen + motion.step / seconds) : SDL_max(0.0f, motion.risen - motion.step / seconds);
}

/* Says so in the log when a flight was not smooth, and to tools/launcher_motion.py in any case. -1 is no picture. */
static void count_flight(SceneFilm film, int picture)
{
    static const struct { const char *name; int count; } films[FILMS] = { { "dive", DIVE_FRAMES }, { "flight", RISE_FRAMES } };
    static struct { int pictures, last; float seconds, longest, stood; } seen[FILMS];
    const float step = seen[film].pictures ? motion.step : 0;

    if (picture >= 0) {
        seen[film].seconds += step;
        seen[film].stood += step;
        seen[film].longest = SDL_max(seen[film].longest, seen[film].stood);
        if (!seen[film].pictures || picture != seen[film].last) {
            seen[film].pictures++;
            seen[film].stood = 0;
        }
        seen[film].last = picture;
    } else if (seen[film].pictures) {
        if (seen[film].pictures < 45 * seen[film].seconds || seen[film].longest > 0.045f || SDL_getenv("FE_LAUNCHER_SCRIPT"))
            log_line(LOG_INFO, "launcher", "%s: %d of %d pictures in %.0f ms, one stood for %.0f ms", films[film].name, seen[film].pictures,
                     films[film].count, seen[film].seconds * 1000, seen[film].longest * 1000);
        SDL_zero(seen[film]);
    }
}

void ui_begin(float way, float lamp, ScenePlace place)
{
    static Uint64 before;
    const Uint64 now = SDL_GetTicksNS();
    const SDL_FRect all = { left, top, STAGE_W * scale, STAGE_H * scale };
    const bool inside = input.x >= 0 && input.y >= 0;
    SDL_FPoint light = { inside ? input.x : STAGE_W / 2.0f, inside ? input.y : STAGE_H / 2.0f };
    int picture;

    /* What is marked gets the light that goes along with the pointer. */
    if (entries.shown && entries.focus >= 0 && entries.focus < entries.last_count) {
        const SDL_FRect *at = &entries.seen[entries.focus].at;

        light = (SDL_FPoint){ at->x + at->w / 2, at->y + at->h / 2 };
    }

    motion.step = before ? SDL_min((float)(now - before) / 1e9f, 0.1f) : 0;
    before = now;
    motion.now += motion.step;
    motion.moving = false;
    go_to(place);
    motion.mouse_x = towards(motion.mouse_x, light.x, 9);
    motion.mouse_y = towards(motion.mouse_y, light.y, 9);
    scene.sway = towards(scene.sway, motion.there && !motion.steady, motion.there ? 18.0f : 45.0f);
    motion.glow = towards(motion.glow, motion.thing != THING_NONE, 9);
    if (motion.thing != THING_NONE)
        motion.last_thing = motion.thing;
    motion.thing = THING_NONE;
    passed(&motion.card, motion.card_used, 0.34f);
    passed(&motion.telegram, motion.telegram_used, 0.5f);
    motion.card_used = motion.telegram_used = false;
    motion.papers = NULL;
    entries.count = 0;
    entries.pointed = entries.covered = false;
    ui_flat();
    /* The margins of a window of another shape. */
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    scene = (SceneState){
        .place = motion.risen >= 1 ? PLACE_GROVE : PLACE_TABLE, .time = calm ? 3 : motion.now, .lamp = lamp,
        .way = motion.now > motion.step ? towards(scene.way, way, 4) : way,
        .x = motion.mouse_x, .y = motion.mouse_y, .sway = scene.sway, .thing = motion.glow > 0 ? motion.last_thing : THING_NONE,
        .glow = motion.glow
    };
    picture = -1;
    if (motion.risen > 0 && motion.risen < 1)
        picture = scene_film(FILM_RISE, (int)(motion.risen * (RISE_FRAMES - 1) + 0.5f), 1, &all);
    else if (!calm && !motion.steady)
        /* So that the way up, or down again, begins without waiting. Not while the other film runs. */
        scene_film_ahead(FILM_RISE, motion.risen < 1 ? 0 : RISE_FRAMES - 1, motion.risen < 1 ? 1 : -1);
    if (picture >= 0)
        motion.papers = rise_papers[picture];
    else
        scene_draw(&scene, &all);
    count_flight(FILM_RISE, picture);
}

bool ui_there(void)
{
    return motion.there;
}

float ui_risen(void)
{
    return motion.risen;
}

float ui_passed(void)
{
    return calm ? -1 : motion.step;
}

float ui_now(void)
{
    return motion.now;
}

void ui_stir(void)
{
    /* Where everything moves anyway the next picture comes by itself. */
    motion.moving |= !ui_moves();
}

SDL_FPoint ui_pointer(void)
{
    return (SDL_FPoint){ motion.mouse_x, motion.mouse_y };
}

static void draw_card(void);

/* The sparks fly further than the picture goes. */
static void cover_margins(void)
{
    const float w = 2 * left + STAGE_W * scale, h = 2 * top + STAGE_H * scale;
    const SDL_FRect margins[] = { { 0, 0, left, h }, { w - left, 0, left + 1, h }, { 0, 0, w, top }, { 0, h - top, w, top + 1 } };

    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    if (left >= 1)
        SDL_RenderFillRects(renderer, margins, 2);
    if (top >= 1)
        SDL_RenderFillRects(renderer, margins + 2, 2);
}

bool ui_end(void)
{
    bool reacted = input.released || input.key_count || input.wishes || input.wheel || entries.activated >= 0
                   || entries.count != entries.last_count || input.wanted[0];

    if (!motion.card_used && motion.card > 0 && motion.risen <= 0) {
        ui_flat();
        draw_card();
    }
    flush();
    cover_margins();
    if (shot_path[0]) {
        SDL_Surface *picture = SDL_RenderReadPixels(renderer, NULL);

        if (!picture || !SDL_SaveBMP(picture, shot_path))
            fprintf(stderr, "Cannot save %s: %s\n", shot_path, SDL_GetError());
        SDL_DestroySurface(picture);
        shot_path[0] = 0;
    }
    SDL_RenderPresent(renderer);
    SDL_SetCursor(entries.pointed ? hand : arrow);
    input.released = input.taken = false;
#ifdef __ANDROID__
    /* A finger that is gone points at nothing. */
    if (touch_now.gone)
        input.x = input.y = -1;
    touch_now.gone = false;
#endif
    input.key_count = 0;
    input.wishes = 0;
    input.wheel = 0;
    entries.activated = -1;
    entries.last_count = entries.count;
    reacted |= settle_focus();
    return reacted || motion.moving;
}

static int glyph_of(int codepoint)
{
    if (codepoint >= 32 && codepoint < 32 + ASCII)
        return codepoint - 32;
    if (codepoint >= 160 && codepoint < 160 + LATIN)
        return ASCII + codepoint - 160;
    for (int i = 0; i < EXTRAS; i++)
        if (extras[i] == codepoint)
            return ASCII + LATIN + i;
    return '?' - 32;
}

/* How much closer two letters stand, in units of the font. Kept, because the font takes long to say. */
static int kerning(const Font *font, int before, int after)
{
    enum { UNKNOWN = INT16_MIN };
    static int16_t *known[2];
    int16_t **table = &known[font->file == font_heading], *pair;

    if (!*table) {
        *table = malloc(sizeof **table * GLYPHS * GLYPHS);
        for (int i = 0; *table && i < GLYPHS * GLYPHS; i++)
            (*table)[i] = UNKNOWN;
    }
    if (!*table)
        return 0;
    pair = *table + glyph_of(before) * GLYPHS + glyph_of(after);
    if (*pair == UNKNOWN)
        *pair = (int16_t)stbtt_GetCodepointKernAdvance(&font->info, before, after);
    return *pair;
}

/* Pixels of the window, before the surface; draws unless ink is INK_COUNT. */
static float write_run(const Font *font, float x, float baseline, UiInk ink, const char *text, size_t length)
{
    const float start = x, k = stbtt_ScaleForMappingEmToPixels(&font->info, font->size * scale);
    const SDL_FColor colour = ink < INK_COUNT ? of_alpha(inks[ink], 1) : (SDL_FColor){ 0 };
    const char *at = text;
    int before = 0;

    while (length) {
        const int codepoint = (int)SDL_StepUTF8(&at, &length);
        stbtt_aligned_quad q;
        float y = baseline;

        if (!codepoint)
            break;
        if (before)
            x += k * kerning(font, before, codepoint);
        stbtt_GetPackedQuad(font->glyphs, atlas_size, atlas_size, glyph_of(codepoint), &x, &y, &q, 0);
        before = codepoint;
        if (ink >= INK_COUNT || q.x1 <= q.x0)
            continue;
        need(atlas, OVER, 4, 6);
        for (int i = 0; i < 4; i++)
            vertices[vertex_count + i] = (SDL_Vertex){
                on_screen((i & 1 ? q.x1 : q.x0) / scale, (i & 2 ? q.y1 : q.y0) / scale), colour,
                { i & 1 ? q.s1 : q.s0, i & 2 ? q.t1 : q.t0 }
            };
        quad(vertex_count, vertex_count + 1, vertex_count + 2, vertex_count + 3);
        vertex_count += 4;
    }
    return x - start;
}

static float width_of(UiFont font, const char *text, size_t length)
{
    return write_run(&fonts[font], 0, 0, INK_COUNT, text, length) / scale;
}

float ui_text_width(UiFont font, const char *text)
{
    return width_of(font, text, strlen(text));
}

/* Letters stand on the middle of a line as they do in every program: with the room above and below them. */
static float write_part(UiFont font, float x, float middle, UiInk ink, const char *text, size_t length)
{
    const float baseline = middle * scale - fonts[font].line / 2 + fonts[font].ascent;

    return write_run(&fonts[font], x * scale, surface.level ? roundf(baseline) : baseline, ink, text, length) / scale;
}

float ui_text(UiFont font, float x, float middle, UiInk ink, const char *text)
{
    return write_part(font, x, middle, ink, text, strlen(text));
}

float ui_sized(UiFont font, float size, float x, float middle, UiInk ink, const char *text)
{
    const Surface before = surface;
    const float by = size / fonts[font].size;
    float width;

    ui_slip(x, middle, 0, by);
    width = ui_text(font, 0, 0, ink, text) * by;
    surface = before;
    return width;
}

float ui_paragraph(UiFont font, float x, float y, float w, UiInk ink, const char *text)
{
    const float line = fonts[font].size * 1.25f, start = y;

    while (*text) {
        size_t fits = 0, length = 0;

        /* Up to the last space that still fits; a longer word stands out. */
        for (;;) {
            const size_t word = strcspn(text + length, " \n");

            if (fits && width_of(font, text, length + word) > w)
                break;
            length += word;
            fits = length;
            if (text[length] != ' ')
                break;
            length++;
        }
        write_part(font, x, y + line / 2, ink, text, fits);
        y += line;
        text += fits;
        if (*text)
            text++;
    }
    return y - start;
}

typedef struct {
    float x, y;
} Point;

static float distance(Point a, Point b)
{
    return hypotf(b.x - a.x, b.y - a.y);
}

/* A line through the points with soft edges, thicker and thinner as a pen leaves it. */
static void ribbon(const Point *points, int count, float width, UiInk ink)
{
    const SDL_FColor solid = of_alpha(inks[ink], 1), clear = { 0 };
    const float soft = 0.8f / scale;

    need(atlas, OVER, 4 * count, 18 * count);
    for (int i = 0; i < count; i++) {
        const Point a = points[i ? i - 1 : 0], b = points[i + 1 < count ? i + 1 : i];
        const float length = distance(a, b), nx = length > 0 ? -(b.y - a.y) / length : 0, ny = length > 0 ? (b.x - a.x) / length : 0;
        const float half = width * (0.36f + 0.28f * noise(points[i].x / 15, points[i].y / 15, 5));
        const float offsets[4] = { -half - soft, -half, half, half + soft };

        for (int k = 0; k < 4; k++)
            vertices[vertex_count + 4 * i + k] = (SDL_Vertex){
                on_screen(points[i].x + nx * offsets[k], points[i].y + ny * offsets[k]), k == 0 || k == 3 ? clear : solid, solid_at
            };
        for (int k = 0; i && k < 3; k++) {
            const int now = vertex_count + 4 * i + k;

            quad(now - 4, now - 3, now, now + 1);
        }
    }
    vertex_count += 4 * count;
}

void ui_line(float x0, float y0, float x1, float y1, float width, UiInk ink)
{
    enum { MAX_POINTS = 200 };
    const float dx = x1 - x0, dy = y1 - y0, length = sqrtf(dx * dx + dy * dy);
    const int count = SDL_clamp((int)(length / 11) + 2, 2, MAX_POINTS);
    Point points[MAX_POINTS];

    if (length <= 0)
        return;
    for (int i = 0; i < count; i++) {
        const float t = (float)i / (count - 1), off = 3.4f * (noise(x0 + t * length / 70, y0 * 0.7f + 3, 11) - 0.5f);

        points[i] = (Point){ x0 + t * dx - off * dy / length, y0 + t * dy + off * dx / length };
    }
    ribbon(points, count, width, ink);
}

void ui_ring(float x, float y, float rx, float ry, float width, UiInk ink)
{
    Point points[64];

    /* The ends pass each other, as when a pen goes round in one go. */
    for (int i = 0; i < 64; i++) {
        const float t = i / 63.0f, angle = -2.2f + t * (2 * PI + 0.35f);
        const float off = 1 + 0.07f * (t - 0.5f) + 0.05f * (noise(t * 5, x + y, 12) - 0.5f);

        points[i] = (Point){ x + rx * off * cosf(angle), y + ry * off * sinf(angle) };
    }
    ribbon(points, 64, width, ink);
}

/* Its edge fades out over `soft` pixels, over one of the window when that is 0. */
static void rectangle(float x, float y, float w, float h, SDL_FColor colour, float soft)
{
    const SDL_FColor solid = of_alpha(colour, 1), clear = { 0 };
    const float out = soft > 0 ? soft : 0.9f / scale;
    int at;

    need(atlas, OVER, 8, 30);
    at = vertex_count;
    for (int i = 0; i < 8; i++) {
        const float away = i < 4 ? 0 : out, side = i & 1 ? w + away : -away, down = i & 2 ? h + away : -away;

        vertices[vertex_count++] = (SDL_Vertex){ on_screen(x + side, y + down), i < 4 ? solid : clear, solid_at };
    }
    quad(at, at + 1, at + 2, at + 3);
    quad(at + 4, at + 5, at, at + 1);
    quad(at + 2, at + 3, at + 6, at + 7);
    quad(at + 4, at, at + 6, at + 2);
    quad(at + 1, at + 5, at + 3, at + 7);
}

void ui_shadow(float x, float y, float w, float h, float strength, float soft)
{
    rectangle(x, y, w, h, (SDL_FColor){ 0, 0, 0, strength }, soft);
}

void ui_undeveloped(float x, float y, float w, float h, float developed)
{
    if (developed < 1)
        rectangle(x, y, w, h, (SDL_FColor){ 0.115f, 0.096f, 0.074f, 0.74f * (1 - developed) }, 0);
}

void ui_frame(float x, float y, float w, float h)
{
    static const SDL_FColor gold = { 1, 0.827f, 0.478f, 1 };
    enum { THICK = 4, AWAY = 4 };
    const float left_ = x - AWAY - THICK, top_ = y - AWAY - THICK, wide = w + 2 * (AWAY + THICK), high = h + 2 * (AWAY + THICK);

    rectangle(left_, top_, wide, THICK, gold, 0);
    rectangle(left_, top_ + high - THICK, wide, THICK, gold, 0);
    rectangle(left_, top_, THICK, high, gold, 0);
    rectangle(left_ + wide - THICK, top_, THICK, high, gold, 0);
}

/* In parts, because in perspective a large picture would bend along the middle of two triangles. `shade` says
 * how bright it is at a place of the stage. */
static void patches(SDL_Texture *texture, Blend blend, const SDL_FRect *part, const SDL_FRect *at, int across, int down,
                    UiShade shade, const void *of)
{
    int first;

    need(texture, blend, (across + 1) * (down + 1), 6 * across * down);
    first = vertex_count;
    for (int i = 0; i < (across + 1) * (down + 1); i++) {
        const float u = (float)(i % (across + 1)) / across, v = (float)(i / (across + 1)) / down;
        float x, y;

        through(surface.to, at->x + u * at->w, at->y + v * at->h, &x, &y);
        vertices[vertex_count++] = (SDL_Vertex){
            { left + x * scale, top + y * scale }, shade(x, y, of), { part->x + u * part->w, part->y + v * part->h }
        };
    }
    for (int i = 0; i < across * down; i++) {
        const int a = first + i / across * (across + 1) + i % across;

        quad(a, a + 1, a + across + 1, a + across + 2);
    }
}

static SDL_FColor evenly(float x, float y, const void *of)
{
    (void)x;
    (void)y;
    return *(const SDL_FColor *)of;
}

static void picture(SDL_Texture *texture, Blend blend, const SDL_FRect *part, float x, float y, float w, float h, SDL_FColor colour)
{
    patches(texture, blend, part, &(SDL_FRect){ x, y, w, h }, 5, 5, evenly, &colour);
}

void ui_shaded(SceneSheet sheet, const SDL_FRect *part, const SDL_FRect *at, int across, int down, UiShade shade, const void *of)
{
    if (scene_sheet(sheet))
        patches(scene_sheet(sheet), OVER, part, at, across, down, shade, of);
}

void ui_print(SceneSheet sheet, const SDL_FRect *part, float x, float y, float w, float h, UiInk ink)
{
    picture(scene_sheet(sheet), INTO, part, x, y, w, h, of_alpha(inks[ink], 1));
}

static const SDL_FRect whole = { 0, 0, 1, 1 };
static const SDL_FColor as_it_is = { 1, 1, 1, 1 };

static float note_y, note_h;

static void draw_card(void)
{
    const float gone = 1 - motion.card;

    ui_slip(0, gone * gone * gone * (STAGE_H - note_y + 60), 0, 1);
    ui_shadow(NOTE_X - 90, note_y - 14, NOTE_W + 180, note_h + 40, 0.55f, 40);
    picture(scene_sheet(SHEET_CARD), OVER, &whole, NOTE_X - 106, note_y - 42, NOTE_W + 212, note_h + 70, as_it_is);
}

void ui_card(float y, float h)
{
    note_y = y;
    note_h = h;
    motion.card_used = true;
    ui_flat();
    draw_card();
    ui_slip(NOTE_X, y + 40, 0, 1);
}

/* One click chooses one entry only: a page it opens may have another under the pointer. */
static bool inside(float px, float py, float x, float y, float w, float h)
{
    if (px < 0 && py < 0)
        return false;
    through(surface.back, px, py, &px, &py);
    return px >= x && px < x + w && py >= y && py < y + h;
}

/* `over` is where the pointer is, `from` and `to` where the button went down and up, `at` its place on the stage. */
static bool entry(bool over, bool from, bool to, SDL_FRect at, const char *label, bool *pointed, bool *focused)
{
    const int id = entries.count < MOST_ENTRIES ? entries.count++ : MOST_ENTRIES - 1;
    Seen *seen = &entries.seen[id];

    seen->at = at;
    seen->disabled = entries.disabled;
    seen->sideways = false;
    SDL_strlcpy(seen->label, label, sizeof seen->label);
    *pointed = over && !entries.disabled;
    *focused = entries.shown && entries.focus == id && !entries.disabled;
    if (entries.disabled)
        return false;
    entries.pointed |= over;
    if (input.wanted[0] && !strcmp(input.wanted, label)) {
        input.wanted[0] = 0;
        return true;
    }
    if (entries.activated == id)
        return true;
    if (!input.released || input.taken || !from || !to)
        return false;
    input.taken = true;
    return true;
}

/* What this covers on the stage. */
static SDL_FRect on_stage(float x, float y, float w, float h)
{
    float x0 = STAGE_W, y0 = STAGE_H, x1 = 0, y1 = 0;

    for (int i = 0; i < 4; i++) {
        float px, py;

        through(surface.to, i & 1 ? x + w : x, i & 2 ? y + h : y, &px, &py);
        x0 = SDL_min(x0, px);
        y0 = SDL_min(y0, py);
        x1 = SDL_max(x1, px);
        y1 = SDL_max(y1, py);
    }
    return (SDL_FRect){ x0, y0, x1 - x0, y1 - y0 };
}

static bool entry_at(float x, float y, float w, float h, const char *label, bool *pointed, bool *focused)
{
    return entry(inside(input.x, input.y, x, y, w, h), inside(input.down_x, input.down_y, x, y, w, h),
                 inside(input.up_x, input.up_y, x, y, w, h), on_stage(x, y, w, h), label, pointed, focused);
}

bool ui_entry(UiFont font, float x, float middle, const char *label)
{
    const float w = ui_text_width(font, label), h = fonts[font].size * 1.1f + 18;
    bool pointed, focused;
    const bool chosen = entry_at(x - 6, middle - h / 2, w + 12, h, label, &pointed, &focused);

    ui_text(font, x, middle, entries.disabled ? INK_FADED : pointed ? INK_RED : INK, label);
    if (focused)
        ui_frame(x - 6, middle - h / 2, w + 12, h);
    return chosen;
}

bool ui_area(float x, float y, float w, float h, const char *label, bool *pointed)
{
    bool focused;
    const bool chosen = entry_at(x, y, w, h, label, pointed, &focused);

    if (focused)
        ui_frame(x, y, w, h);
    *pointed |= focused;
    return chosen;
}

UiTouch ui_touch(float x, float y, float w, float h, const char *label)
{
    UiTouch touch = { 0 };

    touch.chosen = entry_at(x, y, w, h, label, &touch.pointed, &touch.focused);
    touch.clicked = touch.chosen && input.taken;
    if (touch.clicked)
        through(surface.back, input.up_x, input.up_y, &touch.x, &touch.y);
    else
        through(surface.back, input.x, input.y, &touch.x, &touch.y);
    return touch;
}

void ui_takes_sides(void)
{
    if (entries.count)
        entries.seen[entries.count - 1].sideways = !entries.disabled;
}

bool ui_is_disabled(void)
{
    return entries.disabled;
}

void ui_arrow(float x, float y, float size, UiInk ink)
{
    const SDL_FColor colour = of_alpha(inks[ink], 1);
    const float corners[3][2] = { { x + size / 2, y }, { x - size / 2, y - fabsf(size) * 0.7f }, { x - size / 2, y + fabsf(size) * 0.7f } };

    need(atlas, OVER, 3, 3);
    for (int i = 0; i < 3; i++) {
        vertices[vertex_count] = (SDL_Vertex){ on_screen(corners[i][0], corners[i][1]), colour, solid_at };
        indices[index_count++] = vertex_count++;
    }
}

/* Round, with a soft edge like that of rectangle(). */
static void disc(float x, float y, float radius, SDL_FColor colour)
{
    enum { CORNERS = 28 };
    const SDL_FColor solid = of_alpha(colour, 1), clear = { 0 };
    int first;

    need(atlas, OVER, 2 * CORNERS, 3 * (CORNERS - 2) + 6 * CORNERS);
    first = vertex_count;
    for (int i = 0; i < 2 * CORNERS; i++) {
        const float angle = i / 2 * 2 * PI / CORNERS, reach = i & 1 ? radius + 0.9f / scale : radius;

        vertices[vertex_count++] = (SDL_Vertex){ on_screen(x + reach * cosf(angle), y + reach * sinf(angle)), i & 1 ? clear : solid, solid_at };
    }
    for (int i = 1; i + 1 < CORNERS; i++) {
        indices[index_count++] = first;
        indices[index_count++] = first + 2 * i;
        indices[index_count++] = first + 2 * i + 2;
    }
    for (int i = 0; i < CORNERS; i++) {
        const int now = first + 2 * i, next = first + 2 * ((i + 1) % CORNERS);

        quad(now, now + 1, next, next + 1);
    }
}

void ui_dot(float x, float y, float radius, UiInk ink)
{
    disc(x, y, radius, inks[ink]);
}

void ui_button(UiWish wish, float x, float y)
{
    static const char *const shoulders[][2] = {
        [BUTTONS_XBOX] = { "LB", "RB" }, [BUTTONS_PLAYSTATION] = { "L1", "R1" }, [BUTTONS_NINTENDO] = { "L", "R" },
        [BUTTONS_GAMECUBE] = { "", "Z" }
    };
    enum { RADIUS = 21, WIDE = 62, HIGH = 40, CORNER = 11, SIZE = 27 };
    const ButtonStyle style = entries.controller;
    const bool shoulder = wish == UI_BEFORE || wish == UI_AFTER;
    const char *label = style == BUTTONS_GAMECUBE ? "X" : "B";

    if (style == BUTTONS_2001 || (shoulder && !shoulders[style][wish == UI_AFTER][0]))
        return;
    for (int face = 0; face < 2; face++) {
        const SDL_FColor colour = inks[face ? INK_CREAM : INK_BURNT];
        const float down = face ? 0 : 3.0f, left_ = x - WIDE / 2.0f, top_ = y - HIGH / 2.0f + down;

        if (!shoulder) {
            disc(x, y + down, RADIUS, colour);
            continue;
        }
        /* In one layer each, or the burnt edge would be darker where two parts overlap. */
        rectangle(left_ + CORNER, top_, WIDE - 2 * CORNER, HIGH, colour, 0);
        for (int i = 0; face && i < 4; i++)
            disc(i & 1 ? left_ + WIDE - CORNER : left_ + CORNER, i & 2 ? top_ + HIGH - CORNER : top_ + CORNER, CORNER, colour);
        if (face)
            rectangle(left_, top_ + CORNER, WIDE, HIGH - 2 * CORNER, colour, 0);
    }
    if (shoulder)
        label = shoulders[style][wish == UI_AFTER];
    else if (style == BUTTONS_PLAYSTATION) {
        ui_ring(x, y, 10, 10, 5, INK);
        return;
    }
    ui_sized(FONT_ENTRY, SIZE, x - ui_text_width(FONT_ENTRY, label) * SIZE / 34 / 2, y + 1, INK, label);
}

enum { TAG_H = 44 };

static float tag_width(const char *label)
{
    return ui_text_width(FONT_SMALL, label) * 27 / 26 + 28;
}

void ui_tag(const char *label, float x, float y, float degrees, bool hot, bool down)
{
    const float w = tag_width(label);
    const Surface before = surface;

    ui_near(x, y - 20);
    ui_slip(x, y + TAG_H / 2.0f - (hot ? 4 : 0), hot ? 0 : degrees, hot ? 1.12f : 1);
    ui_shadow(-w / 2, -TAG_H / 2.0f + 3, w, TAG_H, 0.45f, 8);
    rectangle(-1, down ? TAG_H / 2.0f - 2 : -TAG_H / 2.0f - 13, 2, 15, (SDL_FColor){ 0.788f, 0.710f, 0.541f, 1 }, 0);
    rectangle(-w / 2, -TAG_H / 2.0f, w, TAG_H, hot ? (SDL_FColor){ 1, 0.941f, 0.769f, 1 } : (SDL_FColor){ 0.902f, 0.812f, 0.612f, 1 }, 0);
    ui_sized(FONT_SMALL, 27, -w / 2 + 14, 0, INK, label);
    surface = before;
}

void ui_way_sign(const char *label, const char *widest)
{
    enum { STICK = 62, HIGH = 48 };
    const float at = scene.way * (WAY_PLACES - 1), w = ui_text_width(FONT_ENTRY, widest) + 30;
    const int from = SDL_min((int)at, WAY_PLACES - 2);
    const float x = way_places[from][0] + (at - from) * (way_places[from + 1][0] - way_places[from][0]);
    const float y = way_places[from][1] + (at - from) * (way_places[from + 1][1] - way_places[from][1]);
    const Surface before = surface;

    ui_near(x, y);
    ui_slip(x, y, 0, 1);
    ui_shadow(-STICK * 0.6f, -2, STICK * 0.6f, 3, 0.38f, 5);
    rectangle(-2, -STICK, 4, STICK, (SDL_FColor){ 0.36f, 0.21f, 0.10f, 1 }, 0);
    ui_slip(0, -STICK, -2, 1);
    ui_shadow(-w / 2 + 2, -HIGH / 2 + 5, w - 4, HIGH - 2, 0.45f, 9);
    rectangle(-w / 2, -HIGH / 2, w, HIGH, (SDL_FColor){ 0.945f, 0.870f, 0.680f, 1 }, 0);
    ui_text(FONT_ENTRY, -ui_text_width(FONT_ENTRY, label) / 2, 2, INK_RED, label);
    surface = before;
}

void ui_light(TableThing thing)
{
    motion.thing = thing;
}

bool ui_thing(TableThing thing, const char *label, float x, float y, float degrees)
{
    const float points[3][2] = { { input.x, input.y }, { input.down_x, input.down_y }, { input.up_x, input.up_y } };
    const float w = tag_width(label);
    const SDL_FPoint middle = scene_thing_middle(thing);
    bool pointed, focused, on[3], chosen;

    if (entries.start == thing && !entries.disabled) {
        entries.focus = entries.count;
        entries.start = THING_NONE;
    }
    ui_near(x, y - 20);
    for (int i = 0; i < 3; i++)
        on[i] = (scene_thing_at(&scene, points[i][0], points[i][1]) == thing && !(entries.covered && !i))
                || (x > 0 && inside(points[i][0], points[i][1], x - w / 2, y, w, TAG_H));
    /* As if all were of one size: the notebook would be in the way of what lies around it. */
    chosen = entry(on[0], on[1], on[2], (SDL_FRect){ middle.x - 60, middle.y - 60, 120, 120 }, label, &pointed, &focused);
    if (chosen)
        entries.opened = thing;
    if (pointed || focused)
        ui_light(thing);
    if (x > 0)
        ui_tag(label, x, y, degrees, pointed || focused, false);
    return chosen;
}

bool ui_telegram(const char *label)
{
    static const float box[4] = TABLE_TELEGRAM_BOX;
    const float gone = 1 - motion.telegram, away = 460 * gone * gone * gone;
    bool pointed, focused, chosen;

    motion.telegram_used = true;
    if (!ui_beside(PAPER_TELEGRAM))
        return false;
    ui_slip(away, 0, 0, 1);
    ui_shadow(box[0] + 10, box[1] + 22, box[2] - 14, box[3] - 22, 0.5f, 14);
    picture(scene_sheet(SHEET_TELEGRAM), OVER, &whole, box[0], box[1], box[2], box[3], as_it_is);
    lay_on(dive_papers[0][PAPER_TELEGRAM], 780, 540);
    chosen = entry_at(0, 0, 780, 540, label, &pointed, &focused);
    entries.covered = pointed;
    if (pointed || focused) {
        const Surface paper = surface;

        ui_beside(PAPER_TELEGRAM);
        ui_slip(away, 0, 0, 1);
        picture(scene_sheet(SHEET_TELEGRAM), LIGHT, &whole, box[0], box[1], box[2], box[3], (SDL_FColor){ 0.22f, 0.20f, 0.15f, 0 });
        surface = paper;
    }
    if (focused)
        ui_frame(8, 8, 764, 524);
    return chosen;
}

void ui_steady(bool on)
{
    motion.steady = on;
}

void ui_dive_soon(void)
{
    scene_film_ahead(FILM_DIVE, 0, 1);
}

void ui_dark(void)
{
    flush();
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
}

bool ui_dive(float seconds)
{
    static const float rate = 120, dark = 0.35f, length = DIVE_FRAMES / 120.0f;
    const SDL_FRect all = { left, top, STAGE_W * scale, STAGE_H * scale };
    int picture = SDL_min((int)(seconds * rate), DIVE_FRAMES - 1);

    flush();
    if (seconds >= length) {
        count_flight(FILM_DIVE, -1);
        return false;
    }
    picture = scene_film(FILM_DIVE, picture, 1 - smooth(SDL_clamp((seconds - length + dark) / dark, 0.0f, 1.0f)), &all);
    if (picture < 0)
        return false;
    count_flight(FILM_DIVE, picture);
    motion.papers = dive_papers[picture];
    return true;
}
