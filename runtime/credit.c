#include "credit.h"

#include <SDL3/SDL_gpu.h>

#include "gpu/gpu.h"
#include "recomp_types.h"
#include "startup.h"
#include "version.h"

/* Field of the title screen, see docs/game-notes/objects.md. */
enum { TITLE_FONT = 0xCC };

enum { LINES = 2, LONGEST = 160 };
static const float sizes[LINES] = { 11.0f, 9.0f };
/* y counts the 448 lines the game shows from line 16; this is three above their end. */
static const float lowest = 445.0f / 448.0f;

static uint32_t text[LINES];

static int write_texts(void)
{
    char first[LONGEST], second[LONGEST];
    const char *lines[LINES] = { first, second };

    version_credit_lines(gpu_device() ? SDL_GetGPUDeviceDriver(gpu_device()) : NULL, first, second,
                         LONGEST);
    for (int i = 0; i < LINES; i++) {
        if (!text[i] && !(text[i] = game_text_room(LONGEST - 1)))
            return 0;
        game_text_set(text[i], LONGEST - 1, lines[i]);
    }
    return 1;
}

void credit_draw(const TextAddresses *game, uint32_t title, uint32_t context)
{
    const uint32_t font = MEM32(title + TITLE_FONT);
    TextSaved saved;
    float bottom = lowest;

    if (!font || !startup_title_or_menu(title) || (!text[LINES - 1] && !write_texts()))
        return;
    game_text_begin(font, &saved);
    game_text_title_font(game, font);
    for (int line = LINES - 1; line >= 0; line--)
        bottom -= game_text_line(game, font, context, text[line], sizes[line], 0.5f, bottom, TEXT_CENTRE,
                                 TEXT_BOTTOM) * 1.15f;
    game_text_end(font, &saved);
}
