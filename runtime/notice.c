#include "notice.h"

#include <SDL3/SDL_mutex.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_timer.h>

#include "recomp_types.h"

enum { CONTEXT_TARGET = 0x18, LONGEST = 80, SHOWN_MS = 2000 };

static SDL_SpinLock lock;
static char wanted[LONGEST * 2];
static Uint64 until;
static int fresh;

void notice_show(const char *text)
{
    SDL_LockSpinlock(&lock);
    SDL_strlcpy(wanted, text, sizeof wanted);
    until = SDL_GetTicks() + SHOWN_MS;
    fresh = 1;
    SDL_UnlockSpinlock(&lock);
}

void notice_draw(const TextAddresses *game, uint32_t context)
{
    static uint32_t room;
    const uint32_t font = game_text_font();
    char text[sizeof wanted], letters[LONGEST];
    TextSaved saved;
    int changed, shown;

    /* A frame drawn into a texture comes back later as part of another one. */
    if (MEM32(context + CONTEXT_TARGET) || !font)
        return;
    SDL_LockSpinlock(&lock);
    shown = SDL_GetTicks() < until;
    changed = shown && fresh;
    if (changed) {
        SDL_strlcpy(text, wanted, sizeof text);
        fresh = 0;
    }
    SDL_UnlockSpinlock(&lock);
    if (!shown || (!room && !(room = game_text_room(LONGEST - 1))))
        return;
    if (changed) {
        game_text_letters(letters, sizeof letters, text);
        game_text_set(room, LONGEST - 1, letters);
    }
    game_text_begin(font, &saved);
    game_text_line(game, font, context, room, 14.0f, 0.5f, 0.06f, TEXT_CENTRE, TEXT_TOP);
    game_text_end(font, &saved);
}
