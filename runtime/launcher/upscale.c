#include "upscale.h"

#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL_stdinc.h>

enum {
    VISIBLE = 16,               /* alpha from which on a pixel is seen */
    REACH = 3                   /* pixels that colour grows into a hole */
};

/* Where a place beside the picture is in it: again from the other side, or mirrored. */
static int inside(int at, int size, bool wrap)
{
    const int period = wrap ? size : SDL_max(2 * (size - 1), 1);

    at = (at % period + period) % period;
    return wrap || at < size ? at : period - at;
}

/* Whether the edges fit each other as well as neighbours within the picture do. */
static bool tiles(const uint32_t *pixels, int width, int height)
{
    double beside = 0, below = 0, across = 0, down = 0;

    if (width < 16 || height < 16)
        return false;
#define STEP(a, b) (abs((int)((a) >> 16 & 255) - (int)((b) >> 16 & 255)) \
                    + abs((int)((a) >> 8 & 255) - (int)((b) >> 8 & 255)) + abs((int)((a) & 255) - (int)((b) & 255)))
    for (int y = 0; y < height; y++) {
        const uint32_t *row = pixels + (size_t)y * width;

        for (int x = 0; x + 1 < width; x++)
            beside += STEP(row[x], row[x + 1]);
        for (int x = 0; y + 1 < height && x < width; x++)
            below += STEP(row[x], row[x + width]);
        across += STEP(row[0], row[width - 1]);
    }
    for (int x = 0; x < width; x++)
        down += STEP(pixels[x], pixels[(size_t)(height - 1) * width + x]);
#undef STEP
    return across / (3.0 * height) < 1.6 * beside / (3.0 * (width - 1) * height) + 2
           && down / (3.0 * width) < 1.6 * below / (3.0 * width * (height - 1)) + 2;
}

bool upscale_has_holes(const uint32_t *pixels, int width, int height)
{
    for (size_t i = 0; i < (size_t)width * height; i++)
        if (pixels[i] >> 24 < VISIBLE)
            return true;
    return false;
}

/* Black or white where most of what is not seen is just that. Any other colour there belongs to
 * the texture: the game draws it where one ground goes over into another. */
static void find_empty(const uint32_t *pixels, uint8_t *known, size_t count)
{
    size_t hidden = 0, black = 0, white = 0;

    for (int pass = 0; pass < 2; pass++)
        for (size_t i = 0; i < count; i++) {
            const uint32_t r = pixels[i] >> 16 & 255, g = pixels[i] >> 8 & 255, b = pixels[i] & 255;
            const bool is_black = SDL_max(SDL_max(r, g), b) <= 8, is_white = SDL_min(SDL_min(r, g), b) >= 247;

            if (pass) {
                known[i] = pixels[i] >> 24 >= VISIBLE
                           || !((is_black && 5 * black >= 2 * hidden) || (is_white && 5 * white >= 2 * hidden));
            } else if (pixels[i] >> 24 < VISIBLE) {
                hidden++;
                black += is_black;
                white += is_white;
            }
        }
}

/* The colour beside an empty place grows a little into it, or its black would come in as a dark
 * seam. Only a little: what shines is drawn without its transparency, and has to stay black there. */
static void bleed(float *color, uint8_t *known, int width, int height, bool wrap)
{
    const size_t count = (size_t)width * height;
    uint8_t *next = malloc(count);
    bool more = next && memchr(known, 0, count) && memchr(known, 1, count);

    for (int ring = 0; more && ring < REACH; ring++) {
        more = false;
        memcpy(next, known, count);
        for (int y = 0; y < height; y++)
            for (int x = 0; x < width; x++) {
                const size_t at = (size_t)y * width + x;
                float sum[3] = { 0, 0, 0 };
                int weight = 0;

                if (known[at])
                    continue;
                for (int dy = -1; dy <= 1; dy++)
                    for (int dx = -1; dx <= 1; dx++) {
                        const int u = wrap ? inside(x + dx, width, true) : SDL_clamp(x + dx, 0, width - 1);
                        const int v = wrap ? inside(y + dy, height, true) : SDL_clamp(y + dy, 0, height - 1);
                        const size_t from = (size_t)v * width + u;

                        if (!known[from])
                            continue;
                        weight++;
                        for (int i = 0; i < 3; i++)
                            sum[i] += color[3 * from + i];
                    }
                if (!weight)
                    continue;
                for (int i = 0; i < 3; i++)
                    color[3 * at + i] = sum[i] / (float)weight;
                next[at] = 1;
                more = true;
            }
        memcpy(known, next, count);
    }
    free(next);
}

SDL_Surface *upscale_before(const uint32_t *pixels, int width, int height, Upscale *plan)
{
    const size_t count = (size_t)width * height;
    const int margin = SDL_clamp(SDL_min(width, height) / 4, 4, 32);
    const int across = width + 2 * margin, down = height + 2 * margin;
    const bool wrap = tiles(pixels, width, height);
    SDL_Surface *picture = SDL_CreateSurface(across, down, SDL_PIXELFORMAT_RGB24);
    float *color = malloc(3 * count * sizeof *color);
    uint8_t *known = malloc(count);
    size_t whole = 0, none = 0;

    *plan = (Upscale){ .width = width, .height = height, .margin = margin };
    if (!picture || !color || !known) {
        SDL_DestroySurface(picture);
        free(color);
        free(known);
        return NULL;
    }
    for (size_t i = 0; i < count; i++) {
        const uint32_t alpha = pixels[i] >> 24;

        color[3 * i] = (float)(pixels[i] >> 16 & 255);
        color[3 * i + 1] = (float)(pixels[i] >> 8 & 255);
        color[3 * i + 2] = (float)(pixels[i] & 255);
        whole += alpha == 255;
        none += alpha == 0;
    }
    find_empty(pixels, known, count);
    bleed(color, known, width, height, wrap);
    if (whole < count) {
        plan->hard = (double)(whole + none) > 0.97 * (double)count;
        plan->alpha = malloc((size_t)across * down);
    }
    for (int y = 0; y < down; y++) {
        uint8_t *row = (uint8_t *)picture->pixels + (size_t)picture->pitch * y;
        const size_t line = (size_t)inside(y - margin, height, wrap) * width;

        for (int x = 0; x < across; x++) {
            const size_t from = line + inside(x - margin, width, wrap);

            for (int i = 0; i < 3; i++)
                row[3 * x + i] = (uint8_t)SDL_clamp(color[3 * from + i], 0.0f, 255.0f);
            if (plan->alpha)
                plan->alpha[(size_t)y * across + x] = (uint8_t)(pixels[from] >> 24);
        }
    }
    free(color);
    free(known);
    return picture;
}

static double lanczos(double x)
{
    if (x == 0)
        return 1;
    if (x <= -3 || x >= 3)
        return 0;
    x *= SDL_PI_D;
    return 3 * SDL_sin(x) * SDL_sin(x / 3) / (x * x);
}

/* One line of `count` values, `step` bytes apart, into UPSCALE times as many. */
static void stretch(const uint8_t *from, size_t step, int count, uint8_t *to, size_t to_step)
{
    for (int i = 0; i < count * UPSCALE; i++) {
        const double at = (i + 0.5) / UPSCALE;
        const int first = SDL_max((int)(at - 3 + 0.5), 0), last = SDL_min((int)(at + 3 + 0.5), count);
        double sum = 0, weights = 0;

        for (int k = first; k < last; k++) {
            const double weight = lanczos(k + 0.5 - at);

            sum += weight * from[k * step];
            weights += weight;
        }
        to[i * to_step] = (uint8_t)SDL_clamp(sum / weights + 0.5, 0.0, 255.0);
    }
}

/* `parts` values a pixel, rows without gaps. */
static uint8_t *larger(const uint8_t *from, size_t pitch, int width, int height, int parts)
{
    const size_t wide = (size_t)width * UPSCALE * parts;
    uint8_t *between = malloc(wide * height), *to = malloc(wide * height * UPSCALE);

    if (between && to) {
        for (int y = 0; y < height; y++)
            for (int i = 0; i < parts; i++)
                stretch(from + pitch * y + i, (size_t)parts, width, between + wide * y + i, (size_t)parts);
        for (size_t x = 0; x < wide; x++)
            stretch(between + x, wide, height, to + x, wide);
    } else {
        free(to);
        to = NULL;
    }
    free(between);
    return to;
}

SDL_Surface *upscale_soft(const SDL_Surface *picture)
{
    SDL_Surface *large = SDL_CreateSurface(picture->w * UPSCALE, picture->h * UPSCALE, SDL_PIXELFORMAT_RGB24);
    uint8_t *pixels = larger(picture->pixels, (size_t)picture->pitch, picture->w, picture->h, 3);

    if (large && pixels) {
        for (int y = 0; y < large->h; y++)
            memcpy((uint8_t *)large->pixels + (size_t)large->pitch * y, pixels + 3ull * large->w * y, 3ull * large->w);
    } else {
        SDL_DestroySurface(large);
        large = NULL;
    }
    free(pixels);
    return large;
}

SDL_Surface *upscale_after(SDL_Surface *large, const Upscale *plan)
{
    const int across = (plan->width + 2 * plan->margin) * UPSCALE, down = (plan->height + 2 * plan->margin) * UPSCALE;
    const int width = plan->width * UPSCALE, height = plan->height * UPSCALE, cut = plan->margin * UPSCALE;
    SDL_Surface *all = large->w == across && large->h == down ? SDL_ConvertSurface(large, SDL_PIXELFORMAT_ARGB8888) : NULL;
    SDL_Surface *texture = all ? SDL_CreateSurface(width, height, plan->alpha ? SDL_PIXELFORMAT_ARGB8888
                                                                             : SDL_PIXELFORMAT_RGB24) : NULL;
    uint8_t *alpha = NULL;

    if (texture && plan->alpha && !(alpha = larger(plan->alpha, (size_t)across / UPSCALE, across / UPSCALE,
                                                  down / UPSCALE, 1))) {
        SDL_DestroySurface(texture);
        texture = NULL;
    }
    for (int y = 0; texture && y < height; y++) {
        const uint32_t *from = (const uint32_t *)((uint8_t *)all->pixels + (size_t)all->pitch * (y + cut)) + cut;
        uint8_t *to = (uint8_t *)texture->pixels + (size_t)texture->pitch * y;

        for (int x = 0; x < width; x++) {
            if (alpha) {
                const uint8_t a = alpha[(size_t)(y + cut) * across + x + cut];

                ((uint32_t *)to)[x] = (from[x] & 0xFFFFFF) | (uint32_t)(plan->hard ? a >= 128 ? 255 : 0 : a) << 24;
            } else {
                to[3 * x] = (uint8_t)(from[x] >> 16);
                to[3 * x + 1] = (uint8_t)(from[x] >> 8);
                to[3 * x + 2] = (uint8_t)from[x];
            }
        }
    }
    free(alpha);
    SDL_DestroySurface(all);
    return texture;
}
