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
    { SETTING_CHEAT_SPEED, { { NONE, NONE }, { SLOW, NONE }, { VERY_SLOW, NONE }, { FAST, NONE } } },
    { SETTING_CHEAT_CANTEEN, { { NONE, NONE }, { BOTTOMLESS_CANTEEN, NONE } } },
    { SETTING_CHEAT_HYPERPUNCH, { { NONE, NONE }, { HYPERPUNCH, NONE } } },
    { SETTING_CHEAT_STINK_BOMBS, { { NONE, NONE }, { STINK_BOMBS, NONE } } },
    { SETTING_CHEAT_ATARI, { { NONE, NONE }, { PITFALL, PITFALL_2 } } },
};
enum { SWITCHES = sizeof switches / sizeof switches[0] };

void cheats_frame(const CheatAddresses *game)
{
    static int applied[SWITCHES];

    for (int i = 0; i < SWITCHES; i++) {
        int level = setting(switches[i].setting);

        if (level < 0 || level >= 4)
            level = 0;
        /* What this switch set goes, the game's own code may set it again. */
        if (level != applied[i])
            for (int f = 0; f < 2; f++)
                if (switches[i].flags[applied[i]][f] != NONE)
                    MEM8(game->flags + (uint32_t)switches[i].flags[applied[i]][f]) = 0;
        /* Every frame, as the game clears all 13 bytes when a game starts. */
        for (int f = 0; f < 2; f++)
            if (switches[i].flags[level][f] != NONE)
                MEM8(game->flags + (uint32_t)switches[i].flags[level][f]) = 1;
        applied[i] = level;
    }
}
