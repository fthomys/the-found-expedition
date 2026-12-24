/* Makes our button pictures from the disc's as the game does, and writes them out.

       python tools/build.py --program
       python tools/buttons.py                  calls it with the disc's pictures
       build/release/bin/button-sheet OUT.png BASES [PICTURES]
       build/release/bin/button-sheet --keys OUT.png BASE      all keys, made from one picture

   BASES and PICTURES hold four pictures in runtime/button_art.h's order, 32x32
   0xAARRGGBB words each with the rows from the top. */

#include <stdio.h>

#include <SDL3/SDL.h>

#include "button_art.h"
#include "disc.h"
#include "key_art.h"
#include "keys.h"

enum { SIZE = BUTTON_ART_SIZE, LARGE = 8, GAP = 16, WORDS = SIZE * SIZE };

static uint32_t over(uint32_t ground, uint32_t color)
{
    const uint32_t alpha = color >> 24;
    uint32_t out = 0xFF000000u;

    for (int shift = 0; shift < 24; shift += 8)
        out |= ((ground >> shift & 0xFF) * (255 - alpha) + (color >> shift & 0xFF) * alpha) / 255 << shift;
    return out;
}

static uint32_t *row_of(SDL_Surface *sheet, int y)
{
    return (uint32_t *)((uint8_t *)sheet->pixels + y * sheet->pitch);
}

/* Every key and the mouse in each language, on the paper of a hint and at a size at which one sees them. */
static int key_sheet(const char *out, const char *from)
{
    enum { COLUMNS = 16, CELL = KEY_ART_SIZE / 2 + 8 };
    static uint32_t pixels[KEY_ART_SIZE * KEY_ART_SIZE];
    static const int cross[4] = { SDL_SCANCODE_W, SDL_SCANCODE_A, SDL_SCANCODE_S, SDL_SCANCODE_D };
    static const char *const ways[] = { "1111", "1000", "0010", "0101", "1010" };
    size_t size = 0;
    uint32_t *base = SDL_LoadFile(from, &size);
    SDL_Surface *sheet = SDL_CreateSurface(COLUMNS * CELL, 19 * CELL, SDL_PIXELFORMAT_ARGB8888);
    int count = 0;

    if (!base || size != 4 * KEY_ART_BASE_SIZE * KEY_ART_BASE_SIZE || !sheet || !SDL_InitSubSystem(SDL_INIT_VIDEO))
        return 1;
    SDL_FillSurfaceRect(sheet, NULL, 0xFFB8A888u);
    for (int language = 0; language < LANGUAGES; language++)
        for (int i = -(int)SDL_arraysize(ways); i < KEY_CODES; i++) {
            int codes[4];

            for (int k = 0; i < 0 && k < 4; k++)
                codes[k] = ways[-1 - i][k] == '1' ? cross[k] : 0;
            if (i < 0 ? !key_art_cross(pixels, codes, language, base) : !key_art_make(pixels, i, language, base))
                continue;
            for (int y = 0; y < KEY_ART_SIZE / 2; y++)
                for (int x = 0; x < KEY_ART_SIZE / 2; x++) {
                    uint32_t *to = &row_of(sheet, count / COLUMNS * CELL + 4 + y)[count % COLUMNS * CELL + 4 + x];

                    *to = over(*to, pixels[2 * y * KEY_ART_SIZE + 2 * x]);
                }
            if (++count == COLUMNS * 18)
                break;
        }
    /* The Switch's, as button_pictures.c makes them. */
    for (int i = 0; i < 10; i++) {
        static const char *const signs[] = { "A", "B", "X", "Y", " L", " R", "ZL", "ZR", "+", "-" };

        if (signs[i][1])
            key_art_word(pixels, signs[i] + (signs[i][0] == ' '), base);
        else
            key_art_round(pixels, signs[i][0], base);
        for (int y = 0; y < KEY_ART_SIZE / 2; y++)
            for (int x = 0; x < KEY_ART_SIZE / 2; x++) {
                uint32_t *to = &row_of(sheet, 18 * CELL + 4 + y)[i * CELL + 4 + x];

                *to = over(*to, pixels[2 * y * KEY_ART_SIZE + 2 * x]);
            }
    }
    printf("%d pictures in %s\n", count, out);
    return SDL_SavePNG(sheet, out) ? 0 : 1;
}

int main(int argc, char **argv)
{
    const int width = GAP + BUTTON_ART_COUNT * (SIZE * LARGE + GAP);
    const int height = GAP + 2 * (SIZE + GAP) + SIZE * LARGE + GAP;
    size_t size = 0;
    const int keys = argc == 4 && !SDL_strcmp(argv[1], "--keys");
    uint32_t *bases = argc > 2 && !keys ? SDL_LoadFile(argv[2], &size) : NULL;
    SDL_IOStream *pictures = argc > 3 && !keys ? SDL_IOFromFile(argv[3], "wb") : NULL;
    SDL_Surface *sheet = SDL_CreateSurface(width, height, SDL_PIXELFORMAT_ARGB8888);
    static uint32_t art[WORDS];

    if (keys)
        return key_sheet(argv[2], argv[3]);
    if (argc < 3 || !sheet || !bases || size != 4 * WORDS * BUTTON_ART_COUNT || (argc > 3 && !pictures)) {
        fprintf(stderr, "usage: button-sheet OUT.png BASES [PICTURES], BASES of %d bytes\n",
                4 * WORDS * BUTTON_ART_COUNT);
        return 1;
    }
    for (int y = 0; y < height; y++)
        for (int x = 0; x < width; x++)
            row_of(sheet, y)[x] = 0xFF808080u;
    for (int i = 0; i < BUTTON_ART_COUNT; i++) {
        const int left = GAP + i * (SIZE * LARGE + GAP);

        if (!button_art_make(art, (ButtonArt)i, bases + i * WORDS))
            fprintf(stderr, "%s has no letters where expected\n", button_art_base[i]);
        if (pictures)
            SDL_WriteIO(pictures, art, sizeof art);
        for (int y = 0; y < SIZE * LARGE; y++)
            for (int x = 0; x < SIZE * LARGE; x++) {
                row_of(sheet, GAP + 2 * (SIZE + GAP) + y)[left + x] =
                    over(0xFF2A3A2Au, art[y / LARGE * SIZE + x / LARGE]);
                if (y < SIZE && x < SIZE) {
                    row_of(sheet, GAP + y)[left + x] = over(0xFF202020u, art[y * SIZE + x]);
                    row_of(sheet, 2 * GAP + SIZE + y)[left + x] = over(0xFFE8E0C8u, art[y * SIZE + x]);
                }
            }
    }
    if (!SDL_SavePNG(sheet, argv[1])) {
        fprintf(stderr, "%s: %s\n", argv[1], SDL_GetError());
        return 1;
    }
    printf("%s\n", argv[1]);
    if (pictures)
        SDL_CloseIO(pictures);
    SDL_free(bases);
    SDL_DestroySurface(sheet);
    return 0;
}
