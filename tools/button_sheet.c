/* Makes our button pictures from the disc's as the game does, and writes them out.

       python tools/build.py --program
       python tools/buttons.py                  calls it with the disc's pictures
       build/release/bin/button-sheet OUT.png BASES [PICTURES]

   BASES holds the four pictures of the disc in runtime/button_art.h's order,
   32x32 0xAARRGGBB words each with the rows from the top. OUT.png shows each
   result as the game gets it, on a dark and on a light ground, and eight times as
   large; PICTURES receives them as they are, in the same layout as BASES. */

#include <stdio.h>

#include <SDL3/SDL.h>

#include "button_art.h"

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

int main(int argc, char **argv)
{
    const int width = GAP + BUTTON_ART_COUNT * (SIZE * LARGE + GAP);
    const int height = GAP + 2 * (SIZE + GAP) + SIZE * LARGE + GAP;
    size_t size = 0;
    uint32_t *bases = argc > 2 ? SDL_LoadFile(argv[2], &size) : NULL;
    SDL_IOStream *pictures = argc > 3 ? SDL_IOFromFile(argv[3], "wb") : NULL;
    SDL_Surface *sheet = SDL_CreateSurface(width, height, SDL_PIXELFORMAT_ARGB8888);
    static uint32_t art[WORDS];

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
