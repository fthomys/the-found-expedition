#include "credit.h"

#include <string.h>

#include <SDL3/SDL_gpu.h>

#include "gpu/gpu.h"
#include "recomp_types.h"
#include "startup.h"
#include "version.h"
#include "xbox_memory_layout.h"

/* Fields of the title screen, the font and the graphics object, see docs/game-notes.md. */
enum {
    TITLE_FONT = 0xCC,
    FONT_SIZE = 0x50, FONT_SIZE_BYTES = 12, FONT_COLOR = 0x5C, FONT_COLOR_BYTES = 16,
    SCREEN_WIDTH = 0x0C, SCREEN_HEIGHT = 0x10,
    CENTRE = 2, BOTTOM = 1, WIDE = 1
};

enum { LINES = 2, LONGEST = 160 };
static const float sizes[LINES] = { 11.0f, 9.0f };
/* y counts the 448 lines the game shows from line 16; this is three above their end. */
static const float lowest = 445.0f / 448.0f;
/* The colours of the game's own light writing on the title screen. */
static const float light[4] = { 0.76f, 0.70f, 0.55f, 1.0f }, ink[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
static const float around[4][2] = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } };

static uint32_t text[LINES], measured;

static uint32_t bits(float value)
{
    uint32_t word;

    memcpy(&word, &value, sizeof word);
    return word;
}

/* A thiscall whose callee takes its arguments off the stack. */
static void call(uint32_t function, uint32_t object, int count, const uint32_t *arguments)
{
    for (int i = count - 1; i >= 0; i--)
        PUSH32(g_esp, arguments[i]);
    PUSH32(g_esp, 0);
    g_ecx = object;
    recomp_lookup(function)();
}

/* UTF-16 in guest memory, which the game reads only while it draws. */
static int write_texts(void)
{
    char first[LONGEST], second[LONGEST];
    const char *lines[LINES] = { first, second };
    const uint32_t memory = xbox_HeapAlloc(LINES * 2 * LONGEST + 8, 16);

    if (!memory)
        return 0;
    version_credit_lines(gpu_device() ? SDL_GetGPUDeviceDriver(gpu_device()) : NULL, first, second,
                         LONGEST);
    for (int i = 0; i < LINES; i++) {
        const size_t length = SDL_min(strlen(lines[i]), (size_t)LONGEST - 1);

        text[i] = memory + (uint32_t)(i * 2 * LONGEST);
        for (size_t j = 0; j < length; j++)
            MEM16(text[i] + 2 * j) = (uint8_t)lines[i][j];
        MEM16(text[i] + 2 * length) = 0;
    }
    measured = memory + LINES * 2 * LONGEST;
    return 1;
}

static void set_color(uint32_t font, const float color[4])
{
    for (int i = 0; i < 4; i++)
        MEMF(font + FONT_COLOR + 4 * i) = color[i];
}

static void write(const CreditAddresses *game, uint32_t font, uint32_t context, int line,
                  float x, float y)
{
    const uint32_t arguments[] = { context, text[line], WIDE, bits(x), bits(y), CENTRE, BOTTOM, 0 };

    call(game->draw, font, 8, arguments);
}

/* Returns the height of the line, from 0 to 1 of the screen. */
static float draw_line(const CreditAddresses *game, uint32_t font, uint32_t context, int line,
                       float bottom)
{
    const uint32_t screen = MEM32(game->screen);
    const float width = (float)MEM32(screen + SCREEN_WIDTH);
    const float height = (float)MEM32(screen + SCREEN_HEIGHT);
    const uint32_t size[] = { bits(sizes[line]), bits(height / width), 1 };
    const uint32_t measure[] = { measured, text[line], WIDE, 0 };

    call(game->set_size, font, 3, size);
    call(game->rebind, font, 1, &context);
    set_color(font, ink);
    for (int i = 0; i < 4; i++)
        write(game, font, context, line, 0.5f + around[i][0] / width, bottom + around[i][1] / height);
    set_color(font, light);
    write(game, font, context, line, 0.5f, bottom);
    call(game->measure, font, 4, measure);
    return MEMF(measured + 4);
}

void credit_draw(const CreditAddresses *game, uint32_t title, uint32_t context)
{
    const uint32_t font = MEM32(title + TITLE_FONT);
    const uint32_t eax = g_eax, ecx = g_ecx, edx = g_edx;
    uint8_t size[FONT_SIZE_BYTES], color[FONT_COLOR_BYTES];
    float bottom = lowest;

    if (!font || !startup_title_or_menu(title) || (!text[0] && !write_texts()))
        return;
    /* The font is the game's own, and other writing expects it as it was. */
    memcpy(size, (const void *)XBOX_PTR(font + FONT_SIZE), sizeof size);
    memcpy(color, (const void *)XBOX_PTR(font + FONT_COLOR), sizeof color);
    for (int line = LINES - 1; line >= 0; line--)
        bottom -= draw_line(game, font, context, line, bottom) * 1.15f;
    memcpy((void *)XBOX_PTR(font + FONT_SIZE), size, sizeof size);
    memcpy((void *)XBOX_PTR(font + FONT_COLOR), color, sizeof color);
    g_eax = eax;
    g_ecx = ecx;
    g_edx = edx;
}
