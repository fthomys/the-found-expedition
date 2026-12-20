#include "frame_rate.h"

#include <stdio.h>
#include <string.h>

#include <SDL3/SDL_timer.h>

#include "gpu/wide.h"
#include "recomp_types.h"
#include "settings.h"

/* What the context draws into, 0 for the screen, see docs/game-notes.md. */
enum { CONTEXT_TARGET = 0x18 };

enum { LONGEST = 48 };
static const float size = 10.0f, left = 8.0f / 640.0f, top = 6.0f / 448.0f;

static struct {
    Uint64 start, last, gap;    /* ns */
    int frames, ready;          /* ready: a whole second has been counted */
    uint32_t text;              /* in guest memory */
} rate;

static void count(void)
{
    const Uint64 now = SDL_GetTicksNS();
    char line[LONGEST];
    double seconds;

    if (rate.last && now - rate.last > rate.gap)
        rate.gap = now - rate.last;
    rate.last = now;
    if (!rate.start) {
        rate.start = now;
        return;
    }
    rate.frames++;
    if (now - rate.start < SDL_NS_PER_SECOND)
        return;
    seconds = (double)(now - rate.start) / SDL_NS_PER_SECOND;
    snprintf(line, sizeof line, "%.0f fps  %.1f ms  max %.1f ms", rate.frames / seconds,
             seconds * 1000.0 / rate.frames, (double)rate.gap / SDL_NS_PER_MS);
    game_text_set(rate.text, LONGEST - 1, line);
    rate.ready = 1;
    rate.start = now;
    rate.frames = 0;
    rate.gap = 0;
}

void frame_rate_draw(const TextAddresses *game, uint32_t context)
{
    TextSaved saved;
    uint32_t font;
    float squeeze;

    /* A frame drawn into a texture comes back later as part of another one. */
    if (MEM32(context + CONTEXT_TARGET))
        return;

    /* Counting starts again when the setting comes on, so the time it was off does not show. */
    if (!setting(SETTING_SHOW_FRAME_RATE)) {
        const uint32_t text = rate.text;

        memset(&rate, 0, sizeof rate);
        rate.text = text;
        return;
    }
    if (!rate.text && !(rate.text = game_text_room(LONGEST - 1)))
        return;
    count();
    if (!rate.ready || !(font = game_text_font()))
        return;
    /* Flat drawings stay in the middle of a wide window; the line goes to its edge. */
    squeeze = wide_squeeze();
    game_text_begin(font, &saved);
    game_text_line(game, font, context, rate.text, size, left - (1.0f - squeeze) / (2.0f * squeeze), top,
                   TEXT_LEFT, TEXT_TOP);
    game_text_end(font, &saved);
}
