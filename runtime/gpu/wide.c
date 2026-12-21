#include "wide.h"

#include <math.h>

#include "nv2a_vsh_interp.h"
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

typedef struct {
    const float (*flat)[4];
    float low[2], high[2];
    int seen;
} Covered;

static void cover(const float in[16][4], void *context)
{
    Covered *box = context;
    Nv2aVshOutput out;
    float at[2];

    if (!nv2a_vsh_run(in, &out) || !(out.pos[3] > 0.0f))
        return;
    /* The program ends in pixels; the flat matrix says where 0 and 1 of the display lie. */
    at[0] = 2.0f * (out.pos[0] - box->flat[0][3]) / box->flat[0][0] - 1.0f;
    at[1] = 1.0f - 2.0f * (out.pos[1] - box->flat[1][3]) / box->flat[1][1];
    for (int axis = 0; axis < 2; axis++) {
        box->low[axis] = box->seen && box->low[axis] < at[axis] ? box->low[axis] : at[axis];
        box->high[axis] = box->seen && box->high[axis] > at[axis] ? box->high[axis] : at[axis];
    }
    box->seen = 1;
}

/* Where the middle of the batch is decides which edge it belongs to. That is where its
 * vertices land, not its origin: the canteen's gold bar hangs on bones in the middle. */
static WideChange display_change(const Nv2aRawBatch *batch)
{
    const float (*c)[4] = batch->constants;
    const float edge = 1.0f - squeeze;
    Covered box = { c + FLAT, { 0.0f }, { 0.0f }, 0 };
    float x, y;

    /* The batch's program and constants are the interpreter's own (patch 0005). */
    if (c[FLAT + 1][1] != 0.0f
        && !vertex_program_writes_constants(batch->program, batch->program_start)
        && vertices_each(batch, vertex_program_inputs(batch->program, batch->program_start),
                         cover, &box)
        && box.seen) {
        x = (box.low[0] + box.high[0]) * 0.5f;
        y = (box.low[1] + box.high[1]) * 0.5f;
    } else {
        const float point[3] = { c[WORLD][3], c[WORLD + 1][3], c[WORLD + 2][3] };
        const float w = product(c[VIEW_PROJECTION + 3], point);

        x = product(c[VIEW_PROJECTION], point) / w;
        y = product(c[VIEW_PROJECTION + 1], point) / w;
    }
    if (y > 0.4f)
        return (WideChange){ squeeze, x < 0.4f ? -edge : edge };
    return (WideChange){ squeeze, x < -0.3f ? -edge : x > 0.3f ? edge : 0.0f };
}

int wide_is_display(const Nv2aRawBatch *batch)
{
    /* Only the camera of the display has the shape of the 640x448 pixels. */
    const float display = 640.0f / 448.0f;
    const float (*c)[4] = batch->constants;

    return c[FLAT][0] == 640.0f && c[PROJECTION][0] > 0.0f
           && fabsf(c[PROJECTION + 1][1] / c[PROJECTION][0] - display) < 0.001f;
}

WideChange wide_change(const Nv2aRawBatch *batch, int flat, const Texture *picture)
{
    /* Anything else goes into a texture, not onto the screen. */
    if (squeeze == 1.0f || batch->constants[FLAT][0] != 640.0f)
        return none;
    if (flat)
        return flat_change(batch, picture);
    if (wide_is_display(batch))
        return display_change(batch);
    return none;
}
