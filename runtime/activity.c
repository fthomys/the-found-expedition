#include "activity.h"

#include <stdio.h>

#include <SDL3/SDL_timer.h>

#include "disc.h"
#include "discord.h"
#include "recomp_types.h"
#include "saves.h"
#include "sound_reverb.h"

/* Fields of the game's objects, see docs/game-notes/objects.md. */
enum { LEVEL_LOADED = 0x1C, LEVEL_NAME = 0x0C };
enum { EVERY_MS = 2000 };

/* The hash of its name, 0 in the main menu. */
static uint32_t level_now(uint32_t holder)
{
    const uint32_t object = MEM32(holder), loaded = object ? MEM32(object + LEVEL_LOADED) : 0;

    return loaded ? MEM32(loaded + LEVEL_NAME) : 0;
}

static int percent_now(const ActivityAddresses *game)
{
    const uint32_t eax = g_eax, ecx = g_ecx, edx = g_edx, esp = g_esp;
    const uint32_t object = MEM32(game->progress);
    double done;

    if (!object)
        return 0;
    PUSH32(g_esp, 0);
    g_ecx = object;
    recomp_lookup(game->percent)();
    done = g_fp_stack[g_fp_top];
    g_fp_top = (g_fp_top + 1) & 7;
    g_eax = eax;
    g_ecx = ecx;
    g_edx = edx;
    g_esp = esp;
    return (int)(done * 100.0);
}

void activity_frame(const ActivityAddresses *game)
{
    static const char *const words[LANGUAGES] = { "%d %% done", "%d %% geschafft", "%d %% accompli" };
    static const char *const menu[LANGUAGES] = { "In the main menu", "Im Hauptmenü", "Dans le menu principal" };
    static uint64_t next;
    static uint32_t before;
    const uint64_t now = SDL_GetTicks();
    const char *title = NULL;
    char done[32] = "";
    uint32_t level;

    if (now < next)
        return;
    next = now + EVERY_MS;
    level = level_now(game->level);
    if (level) {
        title = saves_level_title(level);
        snprintf(done, sizeof done, words[disc->language], percent_now(game));
    }
    if (!level)
        title = menu[disc->language];
    /* A report then says where it happened. */
    if (level != before) {
        fprintf(stderr, "[LEVEL] %08X %s\n", level, title ? title : "");
        sound_reverb_level(level);
    }
    before = level;
    discord_show(title ? title : "", done);
}
