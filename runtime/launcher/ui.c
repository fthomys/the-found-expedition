#include "ui.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "stb_truetype.h"

#include "../icon.h"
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
    [FONT_TEXT] = { font_hand, 21 },
    [FONT_SMALL] = { font_hand, 17 },
    [FONT_ENTRY] = { font_hand, 27 },
    [FONT_HEAD] = { font_hand, 34 },
    [FONT_PLAY] = { font_title, 58 },
    [FONT_TITLE] = { font_title, 50 },
};

static const SDL_FColor inks[INK_COUNT] = {
    [INK] = { 0.16f, 0.12f, 0.08f, 1 },
    [INK_PENCIL] = { 0.35f, 0.29f, 0.22f, 1 },
    [INK_RED] = { 0.61f, 0.16f, 0.09f, 1 },
    [INK_FADED] = { 0.35f, 0.29f, 0.22f, 0.45f },
};

static SDL_Window *window;
static SDL_Renderer *renderer;
static SDL_Texture *atlas, *desk, *book;
static int atlas_size;
static float scale, left, top;
static SDL_Cursor *hand, *arrow;

static struct {
    float x, y, down_x, down_y, up_x, up_y;
    bool held, released, taken;
    SDL_Keycode keys[16];
    int key_count;
} input;

/* Entries count in the order they are drawn. The ring around the focused one comes with
 * the keyboard and goes with the mouse. */
static struct {
    int focus, activated, count, last_count;
    bool shown, pointed, disabled;
} entries;

static char shot_path[1024];

enum { MAX_VERTICES = 6000, MAX_INDICES = 12000 };
static SDL_Vertex vertices[MAX_VERTICES];
static int indices[MAX_INDICES];
static int vertex_count, index_count;
static SDL_Texture *batch_texture;

static void flush(void)
{
    if (index_count)
        SDL_RenderGeometry(renderer, batch_texture, vertices, vertex_count, indices, index_count);
    vertex_count = index_count = 0;
}

static void need(SDL_Texture *texture, int more_vertices, int more_indices)
{
    if (texture != batch_texture || vertex_count + more_vertices > MAX_VERTICES
        || index_count + more_indices > MAX_INDICES)
        flush();
    batch_texture = texture;
}

/* While a note is drawn, all that is on it turns with it, around x, y in design pixels. */
static struct {
    bool on;
    float cos, sin, x, y;
} turn;

/* Screen pixels. */
static void turned(float *x, float *y)
{
    const float cx = left + turn.x * scale, cy = top + turn.y * scale, dx = *x - cx, dy = *y - cy;

    if (!turn.on)
        return;
    *x = cx + dx * turn.cos - dy * turn.sin;
    *y = cy + dx * turn.sin + dy * turn.cos;
}

/* Design pixels, the other way round: where a point of the window lies on the note. */
static void unturned(float x, float y, float *out_x, float *out_y)
{
    const float dx = x - turn.x, dy = y - turn.y;

    *out_x = turn.on ? turn.x + dx * turn.cos + dy * turn.sin : x;
    *out_y = turn.on ? turn.y - dx * turn.sin + dy * turn.cos : y;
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

static float clouds(float x, float y, int seed)
{
    return 0.5f * noise(x, y, seed) + 0.3f * noise(2 * x, 2 * y, seed + 1) + 0.2f * noise(4 * x, 4 * y, seed + 2);
}

static float ramp(float from, float to, float x)
{
    const float t = (x - from) / (to - from);

    return smooth(t < 0 ? 0 : t > 1 ? 1 : t);
}

typedef void (*Paint)(float x, float y, float out[4]);

static SDL_Texture *paint(Paint colour)
{
    uint8_t *pixels = malloc((size_t)UI_W * UI_H * 4);
    SDL_Texture *texture;

    if (!pixels)
        return NULL;
    for (int y = 0; y < UI_H; y++)
        for (int x = 0; x < UI_W; x++) {
            float c[4];

            colour((float)x, (float)y, c);
            for (int i = 0; i < 4; i++)
                pixels[4 * ((size_t)y * UI_W + x) + i] = (uint8_t)(255 * SDL_clamp(c[i], 0.0f, 1.0f) + 0.5f);
        }
    texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, UI_W, UI_H);
    if (texture) {
        SDL_UpdateTexture(texture, NULL, pixels, UI_W * 4);
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_LINEAR);
    }
    free(pixels);
    return texture;
}

/* Dark boards under the notebook, darker towards the corners. */
static void paint_desk(float x, float y, float out[4])
{
    const float board = floorf(y / 124), seam = ramp(0, 3, fmodf(y, 124)) * ramp(0, 3, 124 - fmodf(y, 124));
    const float grain = clouds(x / 90 + board * 17, y / 5, 40 + (int)board);
    const float dx = x / UI_W - 0.5f, dy = y / UI_H - 0.5f;
    const float light = (0.72f + 0.45f * grain) * (0.55f + 0.45f * seam) * (1.1f - 1.1f * (dx * dx + dy * dy));

    out[0] = 0.235f * light;
    out[1] = 0.175f * light;
    out[2] = 0.115f * light;
    out[3] = 1;
}

/* The open notebook with its leather cover, its shadow, and the pages bending into the middle. */
static void paint_book(float x, float y, float out[4])
{
    const float middle = UI_W / 2.0f, side = fabsf(x - middle);
    const float tear = 2.5f * (clouds(x / 7, y / 7, 7) - 0.5f);
    const float page = SDL_min(SDL_min(430 + tear - side, y - 36 - tear), 584 + tear - y);
    const float cover = SDL_min(SDL_min(442 - side, y - 26), 594 - y);

    memset(out, 0, 4 * sizeof *out);
    if (page > 0) {
        const float stain = ramp(0.62f, 0.8f, clouds(x / 130, y / 130, 21));
        const float bend = 1 - 0.42f * expf(-side / 16) - 0.10f * expf(-side / 70);
        const float worn = 1 - 0.16f * (1 - ramp(0, 34, page)) * (0.5f + clouds(x / 30, y / 30, 3));
        const float light = bend * worn * (0.965f + 0.07f * clouds(x / 3, y / 9, 9)) * (1 - 0.09f * stain);

        out[0] = 0.925f * light;
        out[1] = (0.868f - 0.02f * stain) * light;
        out[2] = (0.742f - 0.06f * stain) * light;
        out[3] = ramp(0, 1.5f, page);
        return;
    }
    if (cover > 0) {
        const float light = 0.75f + 0.5f * clouds(x / 6, y / 6, 60);

        out[0] = 0.27f * light;
        out[1] = 0.155f * light;
        out[2] = 0.085f * light;
        out[3] = ramp(0, 1.5f, cover);
        return;
    }
    out[3] = 0.5f * (1 - ramp(0, 24, -cover));
}

static bool pack_fonts(void)
{
    for (int size = 512; size <= 4096; size *= 2) {
        unsigned char *alpha = calloc((size_t)size, (size_t)size), *pixels;
        stbtt_pack_context pack;
        bool fits = true;

        if (!alpha || !stbtt_PackBegin(&pack, alpha, size, size, 0, 1, NULL)) {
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
        pixels = fits ? malloc((size_t)size * size * 4) : NULL;
        if (pixels) {
            for (size_t i = 0; i < (size_t)size * size; i++) {
                memset(pixels + 4 * i, 255, 3);
                pixels[4 * i + 3] = alpha[i];
            }
            if (atlas)
                SDL_DestroyTexture(atlas);
            atlas = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, size, size);
            if (atlas) {
                SDL_UpdateTexture(atlas, NULL, pixels, size * 4);
                SDL_SetTextureBlendMode(atlas, SDL_BLENDMODE_BLEND);
                SDL_SetTextureScaleMode(atlas, SDL_SCALEMODE_LINEAR);
            }
            atlas_size = size;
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
    wanted = SDL_min((float)width / UI_W, (float)height / UI_H);
    left = floorf((width - UI_W * wanted) / 2);
    top = floorf((height - UI_H * wanted) / 2);
    if (wanted == scale && atlas)
        return true;
    scale = wanted;
    return pack_fonts();
}

bool ui_open(const char *title)
{
    const char *driver = NULL;
    float density, size;
    SDL_Rect room;

    if (!SDL_Init(SDL_INIT_VIDEO))
        return false;
    density = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
    if (density <= 0)
        density = 1;
    size = 1.15f * density;
    /* Room for the title bar too, so that the whole notebook stays on a small screen. */
    if (SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &room) && room.w > 0 && room.h > 0)
        size = SDL_min(size, SDL_min(0.96f * room.w / UI_W, (room.h - 40 * density) / UI_H));
    window = SDL_CreateWindow(title, (int)(UI_W * size), (int)(UI_H * size),
                              SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN);
    if (!window)
        return false;
    icon_launcher(window);
#ifdef _WIN32
    /* G-Sync runs the whole screen at the rate of any window with a Direct3D swap chain,
     * and this one draws only when something happens. */
    if (!SDL_GetHint(SDL_HINT_RENDER_DRIVER))
        driver = SDL_SOFTWARE_RENDERER;
#endif
    renderer = SDL_CreateRenderer(window, driver);
    if (!renderer)
        return false;
    SDL_SetRenderVSync(renderer, 1);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    desk = paint(paint_desk);
    book = paint(paint_book);
    hand = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_POINTER);
    arrow = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_DEFAULT);
    input.x = input.y = -1;
    entries.focus = entries.activated = -1;
    if (!desk || !book || !fit_window())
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
    if (renderer)
        SDL_DestroyRenderer(renderer);
    if (window)
        SDL_DestroyWindow(window);
    hand = arrow = NULL;
    renderer = NULL;
    window = NULL;
    atlas = desk = book = NULL;
    scale = 0;
}

SDL_Window *ui_window(void)
{
    return window;
}

static void to_design(float x, float y, float *out_x, float *out_y)
{
    const float density = SDL_GetWindowPixelDensity(window);

    *out_x = (x * density - left) / scale;
    *out_y = (y * density - top) / scale;
}

static void move_focus(int step)
{
    if (!entries.last_count)
        return;
    if (entries.focus < 0)
        entries.focus = step > 0 ? 0 : entries.last_count - 1;
    else if (entries.shown)
        entries.focus = (entries.focus + step + entries.last_count) % entries.last_count;
    entries.shown = true;
}

void ui_event(const SDL_Event *event)
{
    switch (event->type) {
    case SDL_EVENT_MOUSE_MOTION:
        to_design(event->motion.x, event->motion.y, &input.x, &input.y);
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        if (event->button.button == SDL_BUTTON_LEFT) {
            to_design(event->button.x, event->button.y, &input.down_x, &input.down_y);
            input.held = true;
            entries.shown = false;
        }
        break;
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (event->button.button == SDL_BUTTON_LEFT && input.held) {
            to_design(event->button.x, event->button.y, &input.up_x, &input.up_y);
            input.held = false;
            input.released = true;
        }
        break;
    case SDL_EVENT_WINDOW_MOUSE_LEAVE:
        input.x = input.y = -1;
        break;
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
    case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
        fit_window();
        break;
    case SDL_EVENT_KEY_DOWN:
        switch (event->key.key) {
        case SDLK_TAB:
            move_focus(event->key.mod & SDL_KMOD_SHIFT ? -1 : 1);
            break;
        case SDLK_DOWN:
            move_focus(1);
            break;
        case SDLK_UP:
            move_focus(-1);
            break;
        case SDLK_RETURN:
        case SDLK_KP_ENTER:
        case SDLK_SPACE:
            if (entries.shown && entries.focus >= 0) {
                entries.activated = entries.focus;
                break;
            }
            SDL_FALLTHROUGH;
        default:
            if (input.key_count < (int)SDL_arraysize(input.keys))
                input.keys[input.key_count++] = event->key.key;
        }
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

void ui_click(float x, float y)
{
    input.x = input.down_x = input.up_x = x;
    input.y = input.down_y = input.up_y = y;
    input.released = true;
    entries.shown = false;
}

void ui_shot(const char *path)
{
    SDL_strlcpy(shot_path, path, sizeof shot_path);
}

void ui_disabled(bool on)
{
    entries.disabled = on;
}

void ui_new_page(void)
{
    entries.focus = entries.shown ? 0 : -1;
    entries.activated = -1;
}

void ui_begin(void)
{
    const SDL_FRect all = { left, top, UI_W * scale, UI_H * scale };

    entries.count = 0;
    entries.pointed = false;
    /* The margins of a window of another shape. */
    SDL_SetRenderDrawColor(renderer, 18, 13, 9, 255);
    SDL_RenderClear(renderer);
    SDL_RenderTexture(renderer, desk, NULL, &all);
    SDL_RenderTexture(renderer, book, NULL, &all);
}

bool ui_end(void)
{
    const bool reacted = input.released || input.key_count || entries.activated >= 0
                         || entries.count != entries.last_count;

    flush();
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
    input.key_count = 0;
    entries.activated = -1;
    entries.last_count = entries.count;
    if (entries.focus >= entries.count)
        entries.focus = entries.count - 1;
    return reacted;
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

/* Screen pixels; draws unless ink is NULL. */
static float write_run(const Font *font, float x, float baseline, const SDL_FColor *ink, const char *text,
                       size_t length)
{
    const float start = x, k = stbtt_ScaleForMappingEmToPixels(&font->info, font->size * scale);
    const char *at = text;
    int before = 0;

    while (length) {
        const int codepoint = (int)SDL_StepUTF8(&at, &length);
        stbtt_aligned_quad q;
        float y = baseline;

        if (!codepoint)
            break;
        if (before)
            x += k * stbtt_GetCodepointKernAdvance(&font->info, before, codepoint);
        stbtt_GetPackedQuad(font->glyphs, atlas_size, atlas_size, glyph_of(codepoint), &x, &y, &q, 0);
        before = codepoint;
        if (!ink || q.x1 <= q.x0)
            continue;
        need(atlas, 4, 6);
        for (int i = 0; i < 4; i++) {
            float corner_x = i & 1 ? q.x1 : q.x0, corner_y = i & 2 ? q.y1 : q.y0;

            turned(&corner_x, &corner_y);
            vertices[vertex_count + i] = (SDL_Vertex){
                { corner_x, corner_y }, *ink, { i & 1 ? q.s1 : q.s0, i & 2 ? q.t1 : q.t0 }
            };
        }
        quad(vertex_count, vertex_count + 1, vertex_count + 2, vertex_count + 3);
        vertex_count += 4;
    }
    return x - start;
}

float ui_text_width(UiFont font, const char *text)
{
    return write_run(&fonts[font], 0, 0, NULL, text, strlen(text)) / scale;
}

float ui_line_height(UiFont font)
{
    return fonts[font].line / scale;
}

static float write_part(UiFont font, float x, float y, UiInk ink, const char *text, size_t length)
{
    return write_run(&fonts[font], left + x * scale, roundf(top + y * scale + fonts[font].ascent), &inks[ink],
                     text, length) / scale;
}

float ui_text(UiFont font, float x, float y, UiInk ink, const char *text)
{
    return write_part(font, x, y, ink, text, strlen(text));
}

void ui_text_centred(UiFont font, float x, float y, UiInk ink, const char *text)
{
    ui_text(font, x - ui_text_width(font, text) / 2, y, ink, text);
}

float ui_paragraph(UiFont font, float x, float y, float w, UiInk ink, const char *text)
{
    const float line = ui_line_height(font), start = y;

    while (*text) {
        size_t fits = 0, length = 0;

        /* Up to the last space that still fits; a longer word stands out. */
        for (;;) {
            const size_t word = strcspn(text + length, " \n");

            if (fits && write_run(&fonts[font], 0, 0, NULL, text, length + word) / scale > w)
                break;
            length += word;
            fits = length;
            if (text[length] != ' ')
                break;
            length++;
        }
        write_part(font, x, y, ink, text, fits);
        y += line;
        text += fits;
        if (*text)
            text++;
    }
    return y - start;
}

/* A line through the points with soft edges, thicker and thinner as a pen leaves it. */
static void ribbon(const UiPoint *points, int count, float width, UiInk ink)
{
    SDL_FColor solid = inks[ink], clear = solid;

    if (count < 2)
        return;
    clear.a = 0;
    need(NULL, 4 * count, 18 * count);
    for (int i = 0; i < count; i++) {
        const UiPoint a = points[i ? i - 1 : 0], b = points[i + 1 < count ? i + 1 : i];
        const float dx = b.x - a.x, dy = b.y - a.y, length = sqrtf(dx * dx + dy * dy);
        const float nx = length > 0 ? -dy / length : 0, ny = length > 0 ? dx / length : 0;
        const float x = left + points[i].x * scale, y = top + points[i].y * scale;
        const float half = width * scale * (0.36f + 0.28f * noise(points[i].x / 9, points[i].y / 9, 5));
        const float offsets[4] = { -half - 0.8f, -half, half, half + 0.8f };

        for (int k = 0; k < 4; k++) {
            float at_x = x + nx * offsets[k], at_y = y + ny * offsets[k];

            turned(&at_x, &at_y);
            vertices[vertex_count + 4 * i + k] = (SDL_Vertex){
                { at_x, at_y }, k == 0 || k == 3 ? clear : solid, { 0, 0 }
            };
        }
        for (int k = 0; i && k < 3; k++) {
            const int now = vertex_count + 4 * i + k;

            quad(now - 4, now - 3, now, now + 1);
        }
    }
    vertex_count += 4 * count;
}

enum { MAX_POINTS = 400 };

void ui_line(float x0, float y0, float x1, float y1, float width, UiInk ink)
{
    const float dx = x1 - x0, dy = y1 - y0, length = sqrtf(dx * dx + dy * dy);
    const int count = SDL_clamp((int)(length / 7) + 2, 2, MAX_POINTS);
    UiPoint points[MAX_POINTS];

    if (length <= 0)
        return;
    for (int i = 0; i < count; i++) {
        const float t = (float)i / (count - 1);
        const float off = 2.4f * (noise(x0 + t * length / 45, y0 * 0.7f + 3, 11) - 0.5f);

        points[i] = (UiPoint){ x0 + t * dx - off * dy / length, y0 + t * dy + off * dx / length };
    }
    ribbon(points, count, width, ink);
}

void ui_ring(float x, float y, float rx, float ry, float width, UiInk ink)
{
    UiPoint points[64];

    /* The ends pass each other, as when a pen goes round in one go. */
    for (int i = 0; i < 64; i++) {
        const float t = i / 63.0f, angle = -2.2f + t * (2 * PI + 0.35f);
        const float off = 1 + 0.07f * (t - 0.5f) + 0.05f * (noise(t * 5, x + y, 12) - 0.5f);

        points[i] = (UiPoint){ x + rx * off * cosf(angle), y + ry * off * sinf(angle) };
    }
    ribbon(points, 64, width, ink);
}

void ui_cross(float x, float y, float size, float width, UiInk ink)
{
    ui_line(x - size, y - size * 0.9f, x + size, y + size, width, ink);
    ui_line(x + size * 0.95f, y - size, x - size * 0.9f, y + size * 0.95f, width, ink);
}

enum { CURVE_STEPS = 24 };

/* Catmull-Rom: the curve goes through every point. */
static UiPoint curve_point(const UiPoint *p, int count, int segment, float t)
{
    const UiPoint a = p[segment ? segment - 1 : 0], b = p[segment], c = p[segment + 1];
    const UiPoint d = p[segment + 2 < count ? segment + 2 : count - 1];
    const float t2 = t * t, t3 = t2 * t;
    const float ka = -t3 + 2 * t2 - t, kb = 3 * t3 - 5 * t2 + 2, kc = -3 * t3 + 4 * t2 + t, kd = t3 - t2;

    return (UiPoint){ (ka * a.x + kb * b.x + kc * c.x + kd * d.x) / 2,
                      (ka * a.y + kb * b.y + kc * c.y + kd * d.y) / 2 };
}

static float distance(UiPoint a, UiPoint b)
{
    return hypotf(b.x - a.x, b.y - a.y);
}

static float curve_length(const UiPoint *points, int count)
{
    UiPoint before = points[0];
    float length = 0;

    for (int i = 1; i <= (count - 1) * CURVE_STEPS; i++) {
        const UiPoint now = curve_point(points, count, (i - 1) / CURVE_STEPS,
                                        ((i - 1) % CURVE_STEPS + 1) / (float)CURVE_STEPS);
        length += distance(before, now);
        before = now;
    }
    return length;
}

void ui_curve(const UiPoint *points, int count, float width, UiInk ink, bool dashed, float done)
{
    const float end = curve_length(points, count) * SDL_clamp(done, 0.0f, 1.0f), dash = 11, gap = 8;
    UiPoint line[MAX_POINTS], before = points[0];
    float at = 0;
    int used = 0;

    for (int i = 1; i <= (count - 1) * CURVE_STEPS && at < end; i++) {
        const UiPoint now = curve_point(points, count, (i - 1) / CURVE_STEPS,
                                        ((i - 1) % CURVE_STEPS + 1) / (float)CURVE_STEPS);
        const float length = distance(before, now);
        const int parts = (int)(length / 2) + 1;

        for (int k = 0; k < parts && at < end; k++) {
            const float t = (float)k / parts;

            if (dashed && fmodf(at, dash + gap) >= dash) {
                ribbon(line, used, width, ink);
                used = 0;
            } else {
                if (used == MAX_POINTS) {
                    ribbon(line, used, width, ink);
                    line[0] = line[used - 1];
                    used = 1;
                }
                line[used++] = (UiPoint){ before.x + t * (now.x - before.x), before.y + t * (now.y - before.y) };
            }
            at += length / parts;
        }
        before = now;
    }
    ribbon(line, used, width, ink);
}

UiPoint ui_curve_at(const UiPoint *points, int count, float done)
{
    const float end = curve_length(points, count) * SDL_clamp(done, 0.0f, 1.0f);
    UiPoint before = points[0];
    float at = 0;

    for (int i = 1; i <= (count - 1) * CURVE_STEPS; i++) {
        const UiPoint now = curve_point(points, count, (i - 1) / CURVE_STEPS,
                                        ((i - 1) % CURVE_STEPS + 1) / (float)CURVE_STEPS);
        const float length = distance(before, now);

        if (at + length >= end) {
            const float t = length > 0 ? (end - at) / length : 0;

            return (UiPoint){ before.x + t * (now.x - before.x), before.y + t * (now.y - before.y) };
        }
        at += length;
        before = now;
    }
    return points[count - 1];
}

/* One click chooses one entry only: a page it opens may have another under the pointer. */
static bool inside(float px, float py, float x, float y, float w, float h)
{
    unturned(px, py, &px, &py);
    return px >= x && px < x + w && py >= y && py < y + h;
}

static bool entry(float x, float y, float w, float h, bool *pointed, bool *focused)
{
    const int id = entries.count++;
    const bool over = inside(input.x, input.y, x, y, w, h);
    const bool from = inside(input.down_x, input.down_y, x, y, w, h);
    const bool to = inside(input.up_x, input.up_y, x, y, w, h);

    *pointed = over && !entries.disabled;
    *focused = entries.shown && entries.focus == id && !entries.disabled;
    if (entries.disabled)
        return false;
    entries.pointed |= over;
    if (entries.activated == id)
        return true;
    if (!input.released || input.taken || !from || !to)
        return false;
    input.taken = true;
    return true;
}

bool ui_entry(UiFont font, float x, float y, const char *label)
{
    const float w = ui_text_width(font, label), h = SDL_max(ui_line_height(font), 34.0f);
    bool pointed, focused;
    const bool chosen = entry(x - 10, y - 2, w + 20, h + 4, &pointed, &focused);
    const bool play = font == FONT_PLAY;

    ui_text(font, x, y, entries.disabled ? INK_FADED : pointed || play ? INK_RED : INK, label);
    if (pointed)
        ui_line(x - 2, y + h - 1, x + w + 4, y + h - 2, play ? 3.2f : 2.0f, INK_RED);
    if (focused)
        ui_ring(x + w / 2, y + h / 2, w / 2 + 18, h / 2 + 5, 1.8f, INK_RED);
    return chosen;
}

int ui_option(float x, float y, float w, const char *caption, const char *value, bool *pointed)
{
    const float h = 31, length = ui_text_width(FONT_TEXT, value), end = x + w - 18, start = end - length;
    const float middle = y + ui_line_height(FONT_TEXT) / 2;
    const UiInk faded = entries.disabled ? INK_FADED : INK;
    bool over, focused, chosen, clicked;

    chosen = entry(x - 8, y - 3, w + 16, h, &over, &focused);
    clicked = chosen && input.taken;
    ui_text(FONT_TEXT, x, y, faded, caption);
    ui_text(FONT_TEXT, start, y, over || focused ? INK_RED : faded, value);
    *pointed = over || focused;
    if (*pointed) {
        ui_line(start - 9, middle - 6, start - 16, middle, 2, INK_RED);
        ui_line(start - 16, middle, start - 9, middle + 6, 2, INK_RED);
        ui_line(end + 9, middle - 6, end + 16, middle, 2, INK_RED);
        ui_line(end + 16, middle, end + 9, middle + 6, 2, INK_RED);
    }
    if (focused)
        ui_line(x - 2, y + h - 4, x + w + 2, y + h - 5, 1.8f, INK_RED);
    if (clicked && input.up_x >= start - 24 && input.up_x < start + length / 2)
        return -1;
    if (focused && ui_key(SDLK_LEFT))
        return -1;
    return chosen || (focused && ui_key(SDLK_RIGHT));
}

bool ui_choice(float x, float y, const char *label, bool chosen)
{
    const float w = ui_text_width(FONT_ENTRY, label), h = SDL_max(ui_line_height(FONT_ENTRY), 34.0f);
    bool pointed, focused;
    const bool picked = entry(x - 8, y - 2, w + 48, h + 4, &pointed, &focused);

    ui_ring(x + 9, y + h / 2, 8, 8, 1.6f, entries.disabled ? INK_FADED : INK);
    if (chosen)
        ui_cross(x + 9, y + h / 2, 7, 2.8f, entries.disabled ? INK_FADED : INK_RED);
    ui_text(FONT_ENTRY, x + 32, y, entries.disabled ? INK_FADED : pointed ? INK_RED : INK, label);
    if (focused)
        ui_ring(x + 32 + w / 2, y + h / 2, w / 2 + 18, h / 2 + 5, 1.8f, INK_RED);
    return picked;
}

/* A shape filled from its middle. With `soft`, its edge fades out over that many design pixels. */
static void fill(const UiPoint *edge, int count, SDL_FColor colour, float soft)
{
    const int rings = soft > 0 ? 2 : 1;
    SDL_FColor clear = colour;
    UiPoint middle = { 0, 0 };
    float x, y;

    clear.a = 0;
    need(NULL, rings * count + 1, 9 * count);
    for (int i = 0; i < count; i++) {
        middle.x += edge[i].x / count;
        middle.y += edge[i].y / count;
    }
    x = left + middle.x * scale;
    y = top + middle.y * scale;
    turned(&x, &y);
    vertices[vertex_count] = (SDL_Vertex){ { x, y }, colour, { 0, 0 } };
    for (int i = 0; i < count; i++) {
        const float dx = edge[i].x - middle.x, dy = edge[i].y - middle.y, length = hypotf(dx, dy);

        for (int ring = 0; ring < rings; ring++) {
            const float out = ring && length > 0 ? soft / length : 0;

            x = left + (edge[i].x + dx * out) * scale;
            y = top + (edge[i].y + dy * out) * scale;
            turned(&x, &y);
            vertices[vertex_count + 1 + ring * count + i] = (SDL_Vertex){ { x, y }, ring ? clear : colour, { 0, 0 } };
        }
    }
    for (int i = 0; i < count; i++) {
        const int a = vertex_count + 1 + i, b = vertex_count + 1 + (i + 1) % count;

        indices[index_count++] = vertex_count;
        indices[index_count++] = a;
        indices[index_count++] = b;
        if (rings > 1)
            quad(a, b, a + count, b + count);
    }
    vertex_count += rings * count + 1;
}

enum { NOTE_EDGE = 160 };

/* The edge of a slip cut by hand, a little uneven. */
static int slip(float x, float y, float w, float h, UiPoint *out)
{
    const UiPoint corners[5] = { { x, y }, { x + w, y }, { x + w, y + h }, { x, y + h }, { x, y } };
    int count = 0;

    for (int side = 0; side < 4; side++) {
        const UiPoint a = corners[side], b = corners[side + 1];
        const float length = distance(a, b), nx = (b.y - a.y) / length, ny = (a.x - b.x) / length;
        const int steps = SDL_min((int)(length / 10) + 1, NOTE_EDGE / 4);

        for (int i = 0; i < steps; i++) {
            const float t = (float)i / steps, off = 1.6f * (noise(count * 0.6f, 4, 31) - 0.5f);

            out[count++] = (UiPoint){ a.x + t * (b.x - a.x) + nx * off, a.y + t * (b.y - a.y) + ny * off };
        }
    }
    return count;
}

/* A strip of tape across a corner, torn off at both ends. */
static void tape(float x, float y, float degrees)
{
    static const UiPoint shape[10] = {
        { -30, -10 }, { 30, -10 }, { 27, -5 }, { 30, 0 }, { 27, 5 },
        { 30, 10 }, { -30, 10 }, { -27, 5 }, { -30, 0 }, { -27, -5 },
    };
    const float c = cosf(degrees * PI / 180), s = sinf(degrees * PI / 180);
    const SDL_FColor colour = { 0.9f, 0.86f, 0.72f, 0.72f };
    UiPoint edge[10];

    for (int i = 0; i < 10; i++)
        edge[i] = (UiPoint){ x + shape[i].x * c - shape[i].y * s, y + shape[i].x * s + shape[i].y * c };
    fill(edge, 10, colour, 0);
}

enum { NOTE_PAD = 18, NOTE_GAP = 14 };

float ui_note_width(const char *head, const char *line, const char *label)
{
    return SDL_max(SDL_max(ui_text_width(FONT_ENTRY, head), ui_text_width(FONT_SMALL, line)),
                   ui_text_width(FONT_ENTRY, label)) + 2 * NOTE_PAD;
}

bool ui_note(float x, float y, float degrees, const char *head, const char *line, const char *label)
{
    const float big = ui_line_height(FONT_ENTRY), small = ui_line_height(FONT_SMALL);
    const float w = ui_note_width(head, line, label), h = 2 * NOTE_GAP + 2 * big + small + 6;
    const float label_y = y + h - NOTE_GAP - big, label_w = ui_text_width(FONT_ENTRY, label);
    const SDL_FColor shadow = { 0.08f, 0.05f, 0.02f, 0.3f }, paper = { 0.985f, 0.955f, 0.85f, 1 };
    UiPoint edge[NOTE_EDGE], shade[NOTE_EDGE];
    bool pointed, focused, chosen;
    int count;

    turn.on = true;
    turn.cos = cosf(degrees * PI / 180);
    turn.sin = sinf(degrees * PI / 180);
    turn.x = x + w / 2;
    turn.y = y + h / 2;
    count = slip(x, y, w, h, edge);
    for (int i = 0; i < count; i++)
        shade[i] = (UiPoint){ edge[i].x + 3, edge[i].y + 5 };
    fill(shade, count, shadow, 6);
    fill(edge, count, paper, 0);
    chosen = entry(x, y, w, h, &pointed, &focused);
    ui_text(FONT_ENTRY, x + NOTE_PAD, y + NOTE_GAP, INK, head);
    ui_text(FONT_SMALL, x + NOTE_PAD, y + NOTE_GAP + big, INK_PENCIL, line);
    ui_text(FONT_ENTRY, x + NOTE_PAD, label_y, entries.disabled ? INK_FADED : INK_RED, label);
    ui_line(x + NOTE_PAD - 2, label_y + big - 1, x + NOTE_PAD + label_w + 4, label_y + big - 2,
            pointed ? 3.2f : 2.2f, INK_RED);
    if (focused)
        ui_ring(x + w / 2, y + h / 2, w / 2 + 14, h / 2 + 10, 1.8f, INK_RED);
    tape(x + 8, y + 4, -36);
    tape(x + w - 8, y + 4, 36);
    turn.on = false;
    return chosen;
}
