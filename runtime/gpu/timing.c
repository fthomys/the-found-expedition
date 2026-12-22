#include "timing.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL_atomic.h>
#include <SDL3/SDL_mutex.h>
#include <SDL3/SDL_timer.h>

#include "kernel.h"

static struct {
    uint64_t spent;
    uint32_t count;
} times[TIMES];

static TimingSecond adding, last;
static SDL_SpinLock last_lock;

void timing_last_second(TimingSecond *second)
{
    SDL_LockSpinlock(&last_lock);
    *second = last;
    SDL_UnlockSpinlock(&last_lock);
}

/* Read on the game's thread while this one goes on. */
static void add_to_second(uint64_t now)
{
    static uint64_t since;

    adding.frames++;
    for (int i = 0; i < TIMES; i++) {
        adding.spent[i] += times[i].spent;
        adding.count[i] += times[i].count;
    }
    if (!since)
        since = now;
    if (now - since < SDL_NS_PER_SECOND)
        return;
    SDL_LockSpinlock(&last_lock);
    last = adding;
    SDL_UnlockSpinlock(&last_lock);
    memset(&adding, 0, sizeof adding);
    since = now;
}

uint64_t timing_start(void)
{
    return SDL_GetTicksNS();
}

void timing_end(TimeOf what, uint64_t start)
{
    times[what].spent += SDL_GetTicksNS() - start;
    times[what].count++;
}

static double milliseconds(uint64_t time)
{
    return (double)time / 1e6;
}

void timing_moment(Moment what, uint64_t start)
{
    static SDL_InitState opened;
    static FILE *file;

    if (SDL_ShouldInit(&opened)) {
        const char *path = getenv("FE_FRAME_TIMES");

        file = path ? fopen(path, "w") : NULL;
        SDL_SetInitialized(&opened, true);
    }
    if (file)
        fprintf(file, "%c %.3f %.3f %u\n", "gdsf"[what], milliseconds(start),
                milliseconds(SDL_GetTicksNS()), xbox_VblankCount());
}

void timing_frame(void)
{
    static const char *const names[TIMES] = { "batches", "shaders", "pipelines", "textures", "waits", "reads" };
    static uint64_t before;
    static uint32_t number;
    static double limit = -1;
    const uint64_t now = SDL_GetTicksNS();

    if (limit < 0)
        limit = getenv("FE_SLOW_FRAMES") ? atof(getenv("FE_SLOW_FRAMES")) : 0;
    number++;
    if (limit > 0 && before && milliseconds(now - before) > limit) {
        char line[300];
        int used = snprintf(line, sizeof line, "[SLOW] frame %u at %.2f s: %.1f ms", number, milliseconds(now) / 1000,
                            milliseconds(now - before));

        for (int i = 0; i < TIMES; i++)
            used += snprintf(line + used, sizeof line - (size_t)used, ", %u %s %.1f", times[i].count, names[i],
                             milliseconds(times[i].spent));
        fprintf(stderr, "%s\n", line);
    }
    before = now;
    add_to_second(now);
    memset(times, 0, sizeof times);
}
