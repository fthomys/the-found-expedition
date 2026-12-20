#include "widescreen.h"

#include <string.h>

#include <SDL3/SDL_atomic.h>

#include "disc.h"
#include "recomp_types.h"

enum {
    CAMERA_VALUES = 0x220,      /* a pointer to these: */
    VALUE_ANGLE = 0x38, VALUE_ASPECT = 0x3C, VALUE_NEAR = 0x40, VALUE_FAR = 0x44,
};

/* Our answers end in these bits, so that a camera which still has an older one
 * can be told from a camera with a shape of its own. */
enum { MARK = 0xA5A, MARK_BITS = 0xFFF };

static SDL_AtomicInt current, changed;

void widescreen_set(float aspect)
{
    uint32_t bits;

    SDL_SetAtomicInt(&changed, aspect != 0.0f);
    if (aspect == 0.0f)
        aspect = disc->refresh == 50 ? 1.38f : 1.31f;
    memcpy(&bits, &aspect, sizeof bits);
    SDL_SetAtomicInt(&current, (int)((bits & ~(uint32_t)MARK_BITS) | MARK));
}

static uint32_t answer(void)
{
    if (!SDL_GetAtomicInt(&current))
        widescreen_set(0.0f);
    return (uint32_t)SDL_GetAtomicInt(&current);
}

static int is_old_answer(uint32_t bits)
{
    return (bits & MARK_BITS) == MARK && bits != answer();
}

void widescreen_answer(void)
{
    const uint32_t bits = answer();
    float aspect;

    memcpy(&aspect, &bits, sizeof aspect);
    g_fp_top = (g_fp_top + 7) & 7;
    g_fp_stack[g_fp_top] = aspect;
    g_esp += 4;
}

void widescreen_projection_set(void)
{
    const float flat = WIDESCREEN_FLAT;
    uint32_t notebook;

    /* The notebook does not ask, it names the shape itself. */
    memcpy(&notebook, &flat, sizeof notebook);
    if (is_old_answer(MEM32(g_esp + 8))
        || (MEM32(g_esp + 8) == notebook && SDL_GetAtomicInt(&changed)))
        MEM32(g_esp + 8) = answer();
}

void widescreen_camera_used(uint32_t projection)
{
    const uint32_t camera = g_ecx, eax = g_eax, edx = g_edx;
    const uint32_t values = MEM32(camera + CAMERA_VALUES);

    if (!values || !is_old_answer(MEM32(values + VALUE_ASPECT)))
        return;
    PUSH32(g_esp, MEM32(values + VALUE_FAR));
    PUSH32(g_esp, MEM32(values + VALUE_NEAR));
    PUSH32(g_esp, answer());
    PUSH32(g_esp, MEM32(values + VALUE_ANGLE));
    PUSH32(g_esp, 0);
    recomp_lookup(projection)();
    g_eax = eax;
    g_ecx = camera;
    g_edx = edx;
}
