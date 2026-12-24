#include "key_art.h"

#include <math.h>
#include <string.h>

#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_stdinc.h>

#include "disc.h"
#include "keys.h"
#include "touch_icons.h"

enum { BASE = KEY_ART_BASE_SIZE };
/* How wide the picture is that is made now. All of them are made on one thread. */
static int side = KEY_ART_SIZE;

/* Lengths are in pixels of the game's button pictures, which are 32 wide. */
#define UNIT ((float)side / 32)

/* Letters as lines, two pixels thick and 13 high like those on the game's buttons. Two signs are a point: its
 * column and, in hex, its row. */
static const struct { char name; const char *lines[4]; } letters[] = {
    { 'A', { "0b021030424b", "0646" } }, { 'B', { "003041443505", "35464a3b0b00" } }, { 'C', { "41301002091b3b4a" } },
    { 'D', { "002042492b0b00" } }, { 'E', { "40000b4b", "0535" } }, { 'F', { "40000b", "0535" } },
    { 'G', { "41301002091b3b4a4626" } }, { 'H', { "000b", "404b", "0545" } }, { 'I', { "000b" } },
    { 'J', { "40493b1b0a" } }, { 'K', { "000b", "4006", "154b" } }, { 'L', { "000b4b" } }, { 'M', { "0b0036606b" } },
    { 'N', { "0b004b40" } }, { 'O', { "103042493b1b090210" } }, { 'P', { "0b003041453606" } },
    { 'Q', { "103042493b1b090210", "284b" } }, { 'R', { "0b003041453606", "264b" } }, { 'S', { "41301001041535464a3b1b0a" } },
    { 'T', { "0040", "202b" } }, { 'U', { "00091b3b4940" } }, { 'V', { "002b40" } }, { 'W', { "001b335b60" } },
    { 'X', { "004b", "400b" } }, { 'Y', { "002540", "252b" } }, { 'Z', { "00400b4b" } },
    { '0', { "103042493b1b090210" } }, { '1', { "03202b" } }, { '2', { "02103042440b4b" } },
    { '3', { "011030414435", "1535464a3b1b0a" } }, { '4', { "3b300848" } }, { '5', { "40000535464a3b1b0a" } },
    { '6', { "41301002091b3b4a463505" } }, { '7', { "00401b" } }, { '8', { "103041443515040110", "15060a1b3b4a4635" } },
    { '9', { "46160502103042493b1b0a" } }, { '-', { "0646" } }, { '+', { "0646", "2428" } },
    { ',', { "1a0d" } }, { '.', { "0b0b" } }, { '/', { "400b" } }, { '\\', { "004b" } }, { '\'', { "0003" } },
    { ';', { "1a0d", "1515" } }, { '#', { "0444", "0848", "120a", "423a" } }, { '<', { "42064a" } }, { '=', { "0444", "0848" } },
    { '[', { "30101b3b" } }, { ']', { "00202b0b" } },
    { '^', { "2b20", "042044" } }, { 'v', { "202b", "072b47" } }, { '{', { "0646", "240628" } }, { '}', { "0646", "244628" } },
};

static const char *const *lines_of(char name)
{
    for (size_t i = 0; i < SDL_arraysize(letters); i++)
        if (letters[i].name == name)
            return letters[i].lines;
    return NULL;
}

static int digit(char sign)
{
    return sign >= 'a' ? sign - 'a' + 10 : sign - '0';
}

static float letter_width(char name)
{
    const char *const *lines = lines_of(name);
    int most = 0;

    for (int i = 0; lines && i < 4 && lines[i]; i++)
        for (const char *at = lines[i]; *at; at += 2)
            most = SDL_max(most, digit(*at));
    return (float)most + 2;
}

/* What is short enough for a key. ^ v { } are arrows here, and a line break puts one word above another. */
static bool label_of(char *out, size_t size, int code, int language)
{
    static const struct { int code; const char *text[LANGUAGES]; } words[] = {
        { SDL_SCANCODE_SPACE, { "SPACE", "LEER", "ESPACE" } }, { SDL_SCANCODE_TAB, { "TAB", "TAB", "TAB" } },
        { SDL_SCANCODE_RETURN, { "ENTER", "ENTER", "ENTER" } }, { SDL_SCANCODE_KP_ENTER, { "ENTER", "ENTER", "ENTER" } },
        { SDL_SCANCODE_ESCAPE, { "ESC", "ESC", "ESC" } }, { SDL_SCANCODE_BACKSPACE, { "BACK", "BACK", "RET" } },
        { SDL_SCANCODE_LSHIFT, { "SHIFT", "SHIFT", "MAJ" } }, { SDL_SCANCODE_RSHIFT, { "SHIFT", "SHIFT", "MAJ" } },
        { SDL_SCANCODE_LCTRL, { "CTRL", "STRG", "CTRL" } }, { SDL_SCANCODE_RCTRL, { "CTRL", "STRG", "CTRL" } },
        { SDL_SCANCODE_LALT, { "ALT", "ALT", "ALT" } }, { SDL_SCANCODE_RALT, { "ALT", "ALT", "ALT" } },
        { SDL_SCANCODE_CAPSLOCK, { "CAPS", "CAPS", "CAPS" } }, { SDL_SCANCODE_INSERT, { "INS", "EINF", "INS" } },
        { SDL_SCANCODE_DELETE, { "DEL", "ENTF", "SUPP" } }, { SDL_SCANCODE_HOME, { "HOME", "POS1", "ORIG" } },
        { SDL_SCANCODE_END, { "END", "ENDE", "FIN" } }, { SDL_SCANCODE_PAGEUP, { "PG\n^", "BILD\n^", "PG\n^" } },
        { SDL_SCANCODE_PAGEDOWN, { "PG\nv", "BILD\nv", "PG\nv" } }, { SDL_SCANCODE_UP, { "^", "^", "^" } },
        { SDL_SCANCODE_DOWN, { "v", "v", "v" } }, { SDL_SCANCODE_LEFT, { "{", "{", "{" } },
        { SDL_SCANCODE_RIGHT, { "}", "}", "}" } }, { SDL_SCANCODE_KP_PLUS, { "NUM\n+", "NUM\n+", "NUM\n+" } },
        { SDL_SCANCODE_KP_MINUS, { "NUM\n-", "NUM\n-", "NUM\n-" } }, { SDL_SCANCODE_KP_DIVIDE, { "NUM\n/", "NUM\n/", "NUM\n/" } },
        { SDL_SCANCODE_KP_PERIOD, { "NUM\n.", "NUM\n,", "NUM\n." } },
    };

    for (size_t i = 0; i < SDL_arraysize(words); i++)
        if (words[i].code == code) {
            SDL_strlcpy(out, words[i].text[language], size);
            return true;
        }
    if (code >= SDL_SCANCODE_KP_1 && code <= SDL_SCANCODE_KP_0) {
        SDL_snprintf(out, size, "NUM\n%d", (code - SDL_SCANCODE_KP_1 + 1) % 10);
        return true;
    }
    key_name(out, size, code, language);
    for (char *at = out; *at; at++)
        if (*at >= 'a' && *at <= 'z')
            *at = (char)(*at - 'a' + 'A');
    return out[0] && !out[1] && lines_of(out[0]);
}

static void clear(uint32_t *pixels)
{
    memset(pixels, 0, sizeof *pixels * (size_t)side * (size_t)side);
}

static float mixed(float from, float to, float part)
{
    return from + (to - from) * part;
}

/* Lays a grey over a pixel. `alpha` also makes the picture solid there. */
static void lay(uint32_t *pixel, float grey, float alpha)
{
    const float below = (float)(*pixel >> 24) / 255, solid = alpha + below * (1 - alpha);
    uint32_t out = (uint32_t)(solid * 255 + 0.5f) << 24;

    if (alpha <= 0)
        return;
    for (int shift = 0; shift < 24; shift += 8) {
        const float before = (float)(*pixel >> shift & 0xFF);

        out |= (uint32_t)SDL_clamp((grey * alpha + before * below * (1 - alpha)) / solid + 0.5f, 0.0f, 255.0f) << shift;
    }
    *pixel = out;
}

/* How far a point is outside of a rectangle with round corners; below 0 it is inside. */
static float outside(float x, float y, float w, float h, float round)
{
    const float dx = fabsf(x) - w / 2 + round, dy = fabsf(y) - h / 2 + round;

    return SDL_min(SDL_max(dx, dy), 0.0f) + hypotf(SDL_max(dx, 0.0f), SDL_max(dy, 0.0f)) - round;
}

/* 1 inside, 0 outside, and soft over a pixel between them. */
static float cover(float distance)
{
    return SDL_clamp(0.5f - distance, 0.0f, 1.0f);
}

/* The marble from the middle of the disc's button. */
static float marble(const uint32_t *base, float x, float y)
{
    const float u = SDL_clamp(8 + 15 * x, 0.0f, BASE - 2.0f), v = SDL_clamp(8 + 15 * y, 0.0f, BASE - 2.0f);
    const int left = (int)u, top = (int)v;
    float grey[4];

    for (int i = 0; i < 4; i++) {
        const uint32_t color = base[(top + i / 2) * BASE + left + i % 2];

        grey[i] = (float)((color >> 16 & 0xFF) + (color >> 8 & 0xFF) + (color & 0xFF)) / 3;
    }
    return mixed(mixed(grey[0], grey[1], u - (float)left), mixed(grey[2], grey[3], u - (float)left), v - (float)top);
}

/* A body of marble with a dark edge and the light from above, as the game's shoulder buttons have it. */
static void draw_body(uint32_t *pixels, const uint32_t *base, float x, float y, float w, float h, float round)
{
    const float edge = 1.1f * UNIT, rim = 1.3f * UNIT;

    for (int row = 0; row < side; row++)
        for (int column = 0; column < side; column++) {
            const float dx = (float)column + 0.5f - x, dy = (float)row + 0.5f - y, far = outside(dx, dy, w, h, round);
            const float inner = far + edge, light = 0.55f - 0.45f * dy / (h / 2) + 0.12f * dx / (w / 2);
            float grey;

            if (far > 1)
                continue;
            grey = SDL_min(12 + 1.3f * marble(base, dx / w + 0.5f, dy / h + 0.5f), 84.0f);
            grey = mixed(grey, 190 * SDL_clamp(light, 0.1f, 1.0f), SDL_clamp(1 + inner / rim, 0.0f, 1.0f) * 0.85f);
            grey = mixed(grey, 0, SDL_clamp(inner + 0.5f, 0.0f, 1.0f));
            lay(&pixels[row * side + column], grey, cover(far));
        }
}

/* A line from point to point with round ends. The dark edge below comes first, for all lines. */
static void draw_lines(uint32_t *pixels, const char *lines, float x, float y, float sx, float sy, float thick, float grey)
{
    const size_t points = strlen(lines) / 2;

    for (int row = 0; row < side; row++)
        for (int column = 0; column < side; column++) {
            const float px = (float)column + 0.5f, py = (float)row + 0.5f;
            float nearest = 1e9f;

            for (size_t i = 0; i + 1 < points; i++) {
                const float ax = x + ((float)digit(lines[2 * i]) + 1) * sx, ay = y + ((float)digit(lines[2 * i + 1]) + 1) * sy;
                const float bx = x + ((float)digit(lines[2 * i + 2]) + 1) * sx, by = y + ((float)digit(lines[2 * i + 3]) + 1) * sy;
                const float length = (bx - ax) * (bx - ax) + (by - ay) * (by - ay);
                const float t = length > 0 ? SDL_clamp(((px - ax) * (bx - ax) + (py - ay) * (by - ay)) / length, 0.0f, 1.0f) : 0;

                nearest = SDL_min(nearest, hypotf(px - ax - t * (bx - ax), py - ay - t * (by - ay)));
            }
            lay(&pixels[row * side + column], grey, cover(nearest - thick));
        }
}

/* One word in a box, as large as it goes in there but not larger than `most` times the letters on L and R. */
static void draw_word(uint32_t *pixels, const char *word, size_t length, float x, float y, float w, float h, float most, float grey)
{
    float wide = -1.5f, sx, sy, at;

    for (size_t i = 0; i < length; i++)
        wide += letter_width(word[i]) + 1.5f;
    sx = SDL_min(most * UNIT, w / wide);
    sy = SDL_min(SDL_min(most * UNIT, h / 13), 1.6f * sx);
    for (int pass = 0; pass < 2; pass++) {
        at = x - wide * sx / 2;
        for (size_t i = 0; i < length; i++) {
            const char *const *lines = lines_of(word[i]);

            for (int k = 0; lines && k < 4 && lines[k]; k++)
                draw_lines(pixels, lines[k], at, y - 6.5f * sy + (pass ? 0 : 0.4f * UNIT), sx, sy,
                           sx + (pass ? 0 : 0.5f * UNIT), pass ? grey : 6);
            at += (letter_width(word[i]) + 1.5f) * sx;
        }
    }
}

static void draw_label(uint32_t *pixels, const char *label, float x, float y, float w, float h)
{
    const char *second = strchr(label, '\n');

    if (!second) {
        draw_word(pixels, label, strlen(label), x, y, w, h, 1, 220);
        return;
    }
    draw_word(pixels, label, (size_t)(second - label), x, y - h * 0.32f, w * 0.72f, h * 0.34f, 1, 170);
    draw_word(pixels, second + 1, strlen(second + 1), x, y + h * 0.2f, w, h * 0.58f, 1, 220);
}

/* The mouse, with the part that is meant in the colour of the letters. */
static void draw_mouse(uint32_t *pixels, int code, const uint32_t *base)
{
    const bool wheel = code == MOUSE_WHEEL_UP || code == MOUSE_WHEEL_DOWN;
    const float x = (wheel ? 12.0f : 16.0f) * UNIT, y = 16 * UNIT, w = 20 * UNIT, h = 29 * UNIT;
    const float buttons = y - h / 2 + 12.5f * UNIT;     /* they end here */

    draw_body(pixels, base, x, y, w, h, 9.5f * UNIT);
    for (int row = 0; row < side; row++)
        for (int column = 0; column < side; column++) {
            const float px = (float)column + 0.5f, py = (float)row + 0.5f;
            const float far = outside(px - x, py - y, w, h, 9.5f * UNIT) + 1.9f * UNIT;
            const float split = fabsf(px - x) - 0.45f * UNIT, end = fabsf(py - buttons) - 0.45f * UNIT;
            const float scroll = outside(px - x, py - (y - h / 2 + 8 * UNIT), 3.4f * UNIT, 7.4f * UNIT, 1.7f * UNIT);
            const bool left = px < x;
            uint32_t *pixel = &pixels[row * side + column];

            if (py < buttons && ((code == MOUSE_LEFT && left) || (code == MOUSE_RIGHT && !left)))
                lay(pixel, 220, cover(SDL_max(far, py - buttons)));
            if (py < buttons)
                lay(pixel, 4, SDL_min(cover(split), cover(far)));
            lay(pixel, 4, SDL_min(cover(end), cover(far)));
            lay(pixel, 4, cover(scroll - 0.9f * UNIT));
            lay(pixel, code == MOUSE_MIDDLE || wheel ? 220.0f : 96.0f, cover(scroll));
        }
    if (wheel)
        draw_word(pixels, code == MOUSE_WHEEL_UP ? "^" : "v", 1, 27 * UNIT, y, 9 * UNIT, 16 * UNIT, 1, 220);
    if (code == MOUSE_BACK || code == MOUSE_FORWARD)
        draw_word(pixels, code == MOUSE_BACK ? "4" : "5", 1, x, y + 6.5f * UNIT, 12 * UNIT, 9 * UNIT, 1, 220);
}

void key_art_word(uint32_t *pixels, const char *word, const uint32_t *base)
{
    const float middle = side / 2.0f;

    clear(pixels);
    draw_body(pixels, base, middle, middle, (word[1] ? 31.0f : 27.0f) * UNIT, 26 * UNIT, 4 * UNIT);
    draw_label(pixels, word, middle, middle, (word[1] ? 25.0f : 20.0f) * UNIT, 20 * UNIT);
}

void key_art_round(uint32_t *pixels, char sign, const uint32_t *base)
{
    const bool small = sign == '+' || sign == '-';
    const float middle = side / 2.0f, across = (small ? 22.0f : 28.0f) * UNIT;

    clear(pixels);
    draw_body(pixels, base, middle, middle, across, across, across / 2);
    /* + and - lie half a row below the middle of a letter. */
    if (small)
        draw_word(pixels, &sign, 1, middle, middle - UNIT, 14 * UNIT, 26 * UNIT, 2, 226);
    else
        draw_word(pixels, &sign, 1, middle, middle, 18 * UNIT, 18 * UNIT, 1.35f, 226);
}

int key_art_make(uint32_t *pixels, int code, int language, const uint32_t *base)
{
    char label[32];

    clear(pixels);
    if (code >= MOUSE_LEFT) {
        draw_mouse(pixels, code, base);
        return 1;
    }
    if (!label_of(label, sizeof label, code, language))
        return 0;
    key_art_word(pixels, label, base);
    return 1;
}

int key_art_cross(uint32_t *pixels, const int codes[4], int language, const uint32_t *base)
{
    /* All four are small, two beside or above each other have more room. */
    static const float places[3][4][2] = {
        { { 16, 8.6f }, { 5.4f, 21.6f }, { 16, 21.6f }, { 26.6f, 21.6f } },
        { { 0, 0 }, { 8, 16 }, { 0, 0 }, { 24, 16 } },
        { { 16, 8 }, { 0, 0 }, { 16, 24 }, { 0, 0 } }
    };
    static const float sizes[3][2] = { { 10.4f, 12.4f }, { 15.4f, 21 }, { 18, 15.6f } };
    const int kind = !codes[0] && !codes[2] ? 1 : !codes[1] && !codes[3] ? 2 : 0;
    const float w = sizes[kind][0] * UNIT, h = sizes[kind][1] * UNIT;
    char label[32];

    clear(pixels);
    for (int i = 0; i < 4; i++) {
        const float x = places[kind][i][0] * UNIT, y = places[kind][i][1] * UNIT;

        if (!codes[i])
            continue;
        if (codes[i] >= MOUSE_LEFT || !label_of(label, sizeof label, codes[i], language))
            return 0;
        draw_body(pixels, base, x, y, w, h, 2.8f * UNIT);
        draw_label(pixels, label, x, y, w - 4 * UNIT, h - 4 * UNIT);
    }
    return 1;
}

void key_art_touch(uint32_t *pixels, int size, TouchIcon icon, const uint32_t *base)
{
#define LINES_OF(name, ...) [ICON_##name] = { __VA_ARGS__ },
    static const char *const signs[ICONS + 1][TOUCH_ICON_LINES] = { TOUCH_ICONS(LINES_OF) };
#undef LINES_OF
    /* A sign has 36 digits across, and the line of a digit begins one step in (draw_lines). */
    const float middle = (float)size / 2, step = 0.70f * (float)size / 35, first = middle - 18.5f * step;

    side = size;
    clear(pixels);
    draw_body(pixels, base, middle, middle, 0.96f * (float)size, 0.96f * (float)size, 0.48f * (float)size);
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < TOUCH_ICON_LINES && signs[icon][i]; i++)
            draw_lines(pixels, signs[icon][i], first, first + (pass ? 0 : 0.35f * UNIT), step, step, (pass ? 0.72f : 1.05f) * UNIT,
                       pass ? 226 : 6);
    side = KEY_ART_SIZE;
}

void key_art_ring(uint32_t *pixels, int size)
{
    const float middle = (float)size / 2, outer = 0.46f * (float)size;

    side = size;
    clear(pixels);
    for (int row = 0; row < size; row++)
        for (int column = 0; column < size; column++) {
            const float far = hypotf((float)column + 0.5f - middle, (float)row + 0.5f - middle) - outer;
            uint32_t *pixel = &pixels[row * size + column];

            lay(pixel, 8, 0.34f * cover(far));
            lay(pixel, 6, 0.6f * cover(fabsf(far) - 0.75f * UNIT));
            lay(pixel, 214, 0.9f * cover(fabsf(far) - 0.4f * UNIT));
        }
    side = KEY_ART_SIZE;
}
