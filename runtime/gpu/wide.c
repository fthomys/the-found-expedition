#include "wide.h"

#include <math.h>

#include "shaders.h"
#include "vertices.h"

/* The engine's constants, rows of matrices (docs/game-notes.md). */
enum {
    FLAT = 96 + 20,             /* from 0..1 across the screen to its pixels */
    PROJECTION = 96 + 24, VIEW_PROJECTION = 96 + 32, WORLD = 96 + 44
};

static const WideChange none = { 1.0f, 0.0f }, hidden = { 0.0f, 0.0f };
static float squeeze = 1.0f;

void wide_set_squeeze(float value)
{
    squeeze = value;
}

float wide_squeeze(void)
{
    return squeeze;
}

int wide_is_flat(const uint32_t (*program)[4], uint32_t start)
{
    return vertex_program_reads(program, start, FLAT);
}

/* Fades and the like cover the whole screen and keep doing so. A picture as wide
 * as the screen, such as the legal notice, keeps its shape. Black bars overlap the
 * picture a little; on a screen of 16:9 that is all that is left of them. */
static WideChange flat_change(const Nv2aRawBatch *batch, const Texture *picture)
{
    enum { REAL_PICTURE = 128 };
    const float thin = 0.02f;
    float low = 0.0f, high = 0.0f, top = 0.0f, bottom = 1.0f;

    if (vertices_span(batch, 0, &low, &high) && low < 0.01f && high > 0.99f
        && (!picture || picture->width < REAL_PICTURE))
        return vertices_span(batch, 1, &top, &bottom) && bottom - top < thin ? hidden : none;
    return (WideChange){ squeeze, 0.0f };
}

static float product(const float *row, const float *point)
{
    return row[0] * point[0] + row[1] * point[1] + row[2] * point[2] + row[3];
}

/* Where the middle of the batch is decides which edge it belongs to. */
static WideChange display_change(const Nv2aRawBatch *batch)
{
    const float (*c)[4] = batch->constants;
    const float point[3] = { c[WORLD][3], c[WORLD + 1][3], c[WORLD + 2][3] };
    const float w = product(c[VIEW_PROJECTION + 3], point);
    const float x = product(c[VIEW_PROJECTION], point) / w;
    const float y = product(c[VIEW_PROJECTION + 1], point) / w;
    const float edge = 1.0f - squeeze;

    if (y > 0.4f)
        return (WideChange){ squeeze, x < 0.4f ? -edge : edge };
    return (WideChange){ squeeze, x < -0.3f ? -edge : x > 0.3f ? edge : 0.0f };
}

WideChange wide_change(const Nv2aRawBatch *batch, int flat, const Texture *picture)
{
    /* Only the camera of the display has the shape of the 640x448 pixels. */
    const float display = 640.0f / 448.0f;
    const float (*c)[4] = batch->constants;

    /* Anything else goes into a texture, not onto the screen. */
    if (squeeze == 1.0f || c[FLAT][0] != 640.0f)
        return none;
    if (flat)
        return flat_change(batch, picture);
    if (c[PROJECTION][0] > 0.0f
        && fabsf(c[PROJECTION + 1][1] / c[PROJECTION][0] - display) < 0.001f)
        return display_change(batch);
    return none;
}
