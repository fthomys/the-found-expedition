#include "game_text.h"

#include <stdio.h>
#include <string.h>

#include <SDL3/SDL_stdinc.h>

#include "recomp_types.h"
#include "xbox_memory_layout.h"

/* Fields of the font and the graphics object, see docs/game-notes/objects.md. */
enum {
    FONT_SIZE = 0x50, FONT_COLOR = 0x5C,
    SCREEN_WIDTH = 0x0C, SCREEN_HEIGHT = 0x10,
    WIDE = 1
};

static const uint32_t menu_font = 0x87764092;
/* The colours of the game's own light writing on the title screen. */
static const float light[4] = { 0.76f, 0.70f, 0.55f, 1.0f }, ink[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
static const float around[4][2] = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } };

static uint32_t measured, menu;

static uint32_t bits(float value)
{
    uint32_t word;

    memcpy(&word, &value, sizeof word);
    return word;
}

/* A thiscall whose callee takes its arguments off the stack. */
static uint32_t call(uint32_t function, uint32_t object, int count, const uint32_t *arguments)
{
    for (int i = count - 1; i >= 0; i--)
        PUSH32(g_esp, arguments[i]);
    PUSH32(g_esp, 0);
    g_ecx = object;
    recomp_lookup(function)();
    return g_eax;
}

void game_text_title_font(const TextAddresses *game, uint32_t font)
{
    const uint32_t take[] = { menu_font, 0, 0 };

    if (menu)
        return;
    /* Never given back, so the manager keeps it for us. */
    menu = call(game->font_take, game->fonts, 3, take);
    if (menu != font)
        fprintf(stderr, "[TEXT] the manager gave font %08X, the title screen has %08X\n", menu, font);
}

uint32_t game_text_font(void)
{
    return menu;
}

uint32_t game_text_room(size_t length)
{
    return xbox_HeapAlloc((uint32_t)(2 * (length + 1)), 16);
}

void game_text_letters(char *letters, size_t size, const char *text)
{
    size_t used = 0;
    Uint32 letter;

    while (used + 1 < size && (letter = SDL_StepUTF8(&text, NULL)) != 0)
        letters[used++] = letter < 0x100 ? (char)letter : '?';
    letters[used] = 0;
}

/* UTF-16, which the game reads only while it draws. */
void game_text_set(uint32_t room, size_t length, const char *text)
{
    const size_t used = SDL_min(strlen(text), length);

    for (size_t i = 0; i < used; i++)
        MEM16(room + 2 * i) = (uint8_t)text[i];
    MEM16(room + 2 * used) = 0;
}

void game_text_begin(uint32_t font, TextSaved *saved)
{
    saved->eax = g_eax;
    saved->ecx = g_ecx;
    saved->edx = g_edx;
    memcpy(saved->size, (const void *)XBOX_PTR(font + FONT_SIZE), sizeof saved->size);
    memcpy(saved->color, (const void *)XBOX_PTR(font + FONT_COLOR), sizeof saved->color);
}

void game_text_end(uint32_t font, const TextSaved *saved)
{
    memcpy((void *)XBOX_PTR(font + FONT_SIZE), saved->size, sizeof saved->size);
    memcpy((void *)XBOX_PTR(font + FONT_COLOR), saved->color, sizeof saved->color);
    g_eax = saved->eax;
    g_ecx = saved->ecx;
    g_edx = saved->edx;
}

static void set_color(uint32_t font, const float color[4])
{
    for (int i = 0; i < 4; i++)
        MEMF(font + FONT_COLOR + 4 * i) = color[i];
}

static void write(const TextAddresses *game, uint32_t font, uint32_t context, uint32_t text, float x,
                  float y, TextAcross across, TextDown down)
{
    const uint32_t arguments[] = { context, text, WIDE, bits(x), bits(y), across, down, 0 };

    call(game->draw, font, 8, arguments);
}

float game_text_line(const TextAddresses *game, uint32_t font, uint32_t context, uint32_t text,
                     float size, float x, float y, TextAcross across, TextDown down)
{
    const uint32_t screen = MEM32(game->screen);
    const float width = (float)MEM32(screen + SCREEN_WIDTH);
    const float height = (float)MEM32(screen + SCREEN_HEIGHT);
    const uint32_t sizes[] = { bits(size), bits(height / width), 1 };
    uint32_t measure[] = { measured, text, WIDE, 0 };

    if (!measured && !(measure[0] = measured = xbox_HeapAlloc(8, 16)))
        return 0.0f;
    call(game->set_size, font, 3, sizes);
    call(game->rebind, font, 1, &context);
    set_color(font, ink);
    for (int i = 0; i < 4; i++)
        write(game, font, context, text, x + around[i][0] / width, y + around[i][1] / height, across, down);
    set_color(font, light);
    write(game, font, context, text, x, y, across, down);
    call(game->measure, font, 4, measure);
    return MEMF(measured + 4);
}
