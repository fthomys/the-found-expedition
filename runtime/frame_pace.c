#include "frame_pace.h"

#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL_atomic.h>
#include <SDL3/SDL_stdinc.h>

#include "disc.h"
#include "kernel.h"
#include "recomp_types.h"
#include "settings.h"
#include "window.h"

enum { MOST = 240 };

static SDL_AtomicInt pace;

void frame_pace_frame(const FramePaceAddresses *game)
{
    static uint32_t own;
    int rate = 0;

    if (setting(SETTING_FRAME_RATE)) {
        WindowNumbers screen;

        window_numbers(&screen);
        rate = (int)(screen.refresh + 0.5f);
        /* Without a window the screen the game sees is the blank's rate, for tests. */
        if (!rate && getenv("RECOMP_VBLANK_HZ"))
            rate = atoi(getenv("RECOMP_VBLANK_HZ"));
        /* The game counts a frame as 15 of the shortest at most: at 240 that is 16 a second. */
        rate = SDL_min(rate, MOST);
    }
    if (rate != SDL_GetAtomicInt(&pace)) {
        if (!SDL_GetAtomicInt(&pace))
            own = MEM32(game->shortest_frame);
        else if (!rate && own)
            MEM32(game->shortest_frame) = own;
        xbox_SetVblankRate((unsigned)rate);
        SDL_SetAtomicInt(&pace, rate);
    }
    if (rate) {
        const float shortest = 1.0f / (float)rate;
        uint32_t bits;

        /* Every frame, as the game sets its own again when its device starts. */
        memcpy(&bits, &shortest, sizeof bits);
        MEM32(game->shortest_frame) = bits;
    }
}

int frame_pace_rate(void)
{
    const int rate = SDL_GetAtomicInt(&pace);

    return rate ? rate : disc->refresh;
}
