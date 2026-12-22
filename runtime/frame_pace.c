#include "frame_pace.h"

#include <string.h>

#include <SDL3/SDL_atomic.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_timer.h>

#include "disc.h"
#include "kernel.h"
#include "recomp_types.h"
#include "settings.h"

/* Where the end of a frame keeps the time it measured, seen from the start of the
 * function it passes it to (docs/game-notes/frame-time.md); edi holds it too. */
enum { MEASURED_PASSED = 4, MEASURED_KEPT = 0x14 };

static SDL_AtomicInt pace;

/* As the game sets it when its device starts. */
static float own_shortest(void)
{
    return 1.0f / (float)disc->refresh;
}

void frame_pace_frame(const FramePaceAddresses *game)
{
    const int rate = setting(SETTING_FRAME_RATE);

    if (rate == SDL_GetAtomicInt(&pace))
        return;
    if (!rate)
        MEMF(game->shortest_frame) = own_shortest();
    xbox_SetVblankRate((unsigned)rate);
    SDL_SetAtomicInt(&pace, rate);
}

void frame_pace_measured(const FramePaceAddresses *game)
{
    static Uint64 last;
    const Uint64 now = SDL_GetTicksNS();
    const int paced = SDL_GetAtomicInt(&pace) && last && now > last;
    const float took = (float)(now - last) / (float)SDL_NS_PER_SECOND;

    last = now;
    if (!paced)
        return;
    MEMF(g_esp + MEASURED_PASSED) = took;
    MEMF(g_esp + MEASURED_KEPT) = took;
    memcpy(&g_edi, &took, sizeof g_edi);
    /* No frame counts as shorter than this, none as more than 15 of it: so each one counts
     * as long as it took, up to the disc's own, and a longer one as in 2004. */
    MEMF(game->shortest_frame) = SDL_min(took, own_shortest());
}

void frame_pace_field_status(uint32_t status)
{
    enum { COUNT = 4 };
    static int rate;
    static uint32_t told, from, since;
    const int now = SDL_GetAtomicInt(&pace);
    const uint32_t counted = MEM32(status + COUNT);

    /* The rate can change during a film, which must not see its clock jump. */
    if (now != rate) {
        from = told;
        since = counted;
        rate = now;
    }
    /* Taken from the blanks and not from the time, or a picture would fall now before and now
     * after the frame it is due in. */
    told = from + (rate ? (uint32_t)((uint64_t)(counted - since) * (unsigned)disc->refresh / (unsigned)rate)
                        : counted - since);
    MEM32(status + COUNT) = told;
}

int frame_pace_rate(void)
{
    const int rate = SDL_GetAtomicInt(&pace);

    return rate ? rate : disc->refresh;
}
