#include "button_art.h"

#include <string.h>

enum { SIZE = BUTTON_ART_SIZE, TOP = 9, HEIGHT = 13, WIDTH = 6, GAP = 3 };

/* Our letters, 6 by 13 like the game's: two pixels thick, '#' where they are solid. */
static const struct { char name; const char *rows[HEIGHT]; } letters[] = {
    { 'L', { "##....", "##....", "##....", "##....", "##....", "##....", "##....",
             "##....", "##....", "##....", "##....", "######", "######" } },
    { 'R', { "#####.", "######", "##..##", "##..##", "##..##", "######", "#####.",
             "##.##.", "##..##", "##..##", "##..##", "##..##", "##..##" } },
    { 'B', { "#####.", "######", "##..##", "##..##", "#####.", "#####.", "##..##",
             "##..##", "##..##", "##..##", "##..##", "######", "#####." } },
    { 'T', { "######", "######", "..##..", "..##..", "..##..", "..##..", "..##..",
             "..##..", "..##..", "..##..", "..##..", "..##..", "..##.." } },
};

/* The colours the game's letters are made of: solid, the soft side the light
 * comes from (right and top), and the dim edge around both. */
enum { SOLID = 0xFFDCDCDCu, SOFT = 0xFFB4B4B4u, EDGE = 0xFF3A3A3Au };

static uint32_t brightness(uint32_t color)
{
    return ((color >> 16 & 0xFF) + (color >> 8 & 0xFF) + (color & 0xFF)) / 3;
}

static const char *const *glyph(char name)
{
    for (size_t i = 0; i < sizeof letters / sizeof letters[0]; i++)
        if (letters[i].name == name)
            return letters[i].rows;
    return NULL;
}

/* Whether pixel x, y of the letters is solid: grid is SIZE square. */
static int solid(const uint8_t *grid, int x, int y)
{
    return x >= 0 && y >= 0 && x < SIZE && y < SIZE && grid[y * SIZE + x];
}

int button_art_make(uint32_t *pixels, ButtonArt which, const uint32_t *base)
{
    static const char *const names[BUTTON_ART_COUNT] = { "LB", "RB", "LT", "RT" };
    uint8_t grid[SIZE * SIZE] = { 0 };
    int left = SIZE, right = -1, start;

    memcpy(pixels, base, 4 * SIZE * SIZE);
    /* Where the old letters are: their solid pixels, inside the rim at the sides,
     * then their soft edges. */
    for (int y = TOP + 2; y < TOP + HEIGHT; y++)
        for (int x = 4; x < SIZE - 5; x++)
            if (brightness(base[y * SIZE + x]) >= 180) {
                left = x < left ? x : left;
                right = x > right ? x : right;
            }
    if (right < left)
        return 0;
    left -= 2;
    right += 2;
    /* Out with them, filled with the dark body of the same row. The top row is
     * also the light rim of a shoulder button, which runs on where they were. */
    for (int y = TOP; y < TOP + HEIGHT; y++) {
        int body[SIZE], count = 0, rim = 0;
        uint32_t rim_color = 0;

        for (int x = left; x <= right; x++) {
            const uint32_t value = brightness(base[y * SIZE + x]);

            if (value < 12)
                body[count++] = x;
            else if (y == TOP && value >= 80 && value <= 110 && !rim++)
                rim_color = base[y * SIZE + x];
        }
        for (int x = left; x <= right && count; x++) {
            const uint32_t value = brightness(base[y * SIZE + x]);

            if (y == TOP && rim >= 3)
                pixels[y * SIZE + x] = value >= 30 && (value < 80 || value > 110) ? rim_color : base[y * SIZE + x];
            else
                pixels[y * SIZE + x] = base[y * SIZE + body[x % count]];
        }
    }
    /* In with ours, in the middle of where the old ones were. */
    start = (left + right + 1) / 2 - WIDTH - GAP / 2;
    for (int i = 0; i < 2; i++) {
        const char *const *rows = glyph(names[which][i]);

        for (int y = 0; rows && y < HEIGHT; y++)
            for (int x = 0; x < WIDTH; x++)
                if (rows[y][x] == '#')
                    grid[(TOP + y) * SIZE + start + i * (WIDTH + GAP) + x] = 1;
    }
    for (int y = 0; y < SIZE; y++)
        for (int x = 0; x < SIZE; x++) {
            uint32_t *pixel = &pixels[y * SIZE + x];

            if (solid(grid, x, y))
                *pixel = SOLID;
            else if (solid(grid, x - 1, y) || solid(grid, x, y + 1))
                *pixel = SOFT;
            else if (solid(grid, x + 1, y) || solid(grid, x, y - 1) || solid(grid, x - 2, y)
                     || solid(grid, x - 1, y + 1) || solid(grid, x, y + 2))
                *pixel = EDGE;
        }
    return 1;
}
