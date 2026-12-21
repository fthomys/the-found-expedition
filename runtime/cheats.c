#include "cheats.h"

#include "recomp_types.h"
#include "settings.h"

/* The bytes in the game's order. */
enum {
    NICOLE, NATIVE, NO_GRAVITY, LOW_GRAVITY, SLOW, VERY_SLOW, FAST, RETRO_HARRY,
    PITFALL, PITFALL_2, STINK_BOMBS, BOTTOMLESS_CANTEEN, HYPERPUNCH, FLAGS
};
enum { NONE = -1 };

/* Each setting's levels and the bytes they set; level 0 sets none. */
static const struct {
    SettingId setting;
    int flags[4][2];
} switches[] = {
    { SETTING_CHEAT_OUTFIT, { { NONE, NONE }, { NICOLE, NONE }, { NATIVE, NONE }, { RETRO_HARRY, NONE } } },
    { SETTING_CHEAT_GRAVITY, { { NONE, NONE }, { LOW_GRAVITY, NONE }, { NO_GRAVITY, NONE } } },
    { SETTING_CHEAT_SPEED, { { NONE, NONE }, { SLOW, NONE }, { VERY_SLOW, NONE }, { FAST, NONE } } },
    { SETTING_CHEAT_CANTEEN, { { NONE, NONE }, { BOTTOMLESS_CANTEEN, NONE } } },
    { SETTING_CHEAT_HYPERPUNCH, { { NONE, NONE }, { HYPERPUNCH, NONE } } },
    { SETTING_CHEAT_STINK_BOMBS, { { NONE, NONE }, { STINK_BOMBS, NONE } } },
    { SETTING_CHEAT_ATARI, { { NONE, NONE }, { PITFALL, PITFALL_2 } } },
};
enum { SWITCHES = sizeof switches / sizeof switches[0] };

void cheats_frame(const CheatAddresses *game)
{
    static int revision = -1, applied[SWITCHES];

    if (revision == settings_revision())
        return;
    revision = settings_revision();
    for (int i = 0; i < SWITCHES; i++) {
        const int level = setting(switches[i].setting);

        if (level == applied[i])
            continue;
        /* What this switch set goes, the game's own code may set it again. */
        for (int f = 0; f < 2; f++)
            if (switches[i].flags[applied[i]][f] != NONE)
                MEM8(game->flags + (uint32_t)switches[i].flags[applied[i]][f]) = 0;
        for (int f = 0; f < 2; f++)
            if (level > 0 && level < 4 && switches[i].flags[level][f] != NONE)
                MEM8(game->flags + (uint32_t)switches[i].flags[level][f]) = 1;
        applied[i] = level >= 0 && level < 4 ? level : 0;
    }
}
