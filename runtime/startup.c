#include "startup.h"

#include "recomp_types.h"
#include "settings.h"

/* Both functions go from one numbered state to the next, see docs/game-notes/program.md. */
enum {
    START_NEXT = 0x68, START_LEGAL_NOTICE = 0x16, START_AFTER_FILMS = 0x1E,
    TITLE_STATE = 0x0C, TITLE_NEXT = 0x10,
    TITLE_LOADING = 0, TITLE_FILM = 1, TITLE_SHOWN = 3, TITLE_WAITING = 4,
    TITLE_MENU = 6, TITLE_MENU_SHOWN = 7
};

void startup_step(void)
{
    if (setting(SETTING_QUICK_START) && MEM32(g_ecx + START_NEXT) == START_LEGAL_NOTICE)
        MEM32(g_ecx + START_NEXT) = START_AFTER_FILMS;
}

/* The film still comes when nobody presses a button for a while. */
void startup_title(void)
{
    if (setting(SETTING_QUICK_START) && MEM32(g_ecx + TITLE_STATE) == TITLE_LOADING
        && MEM32(g_ecx + TITLE_NEXT) == TITLE_FILM)
        MEM32(g_ecx + TITLE_NEXT) = TITLE_SHOWN;
}

int startup_title_or_menu(uint32_t title)
{
    const uint32_t state = MEM32(title + TITLE_STATE);

    return state == TITLE_SHOWN || state == TITLE_WAITING || state == TITLE_MENU
        || state == TITLE_MENU_SHOWN;
}
