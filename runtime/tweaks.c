#include "tweaks.h"

#include <stdio.h>
#include <string.h>

#include "recomp_types.h"
#include "settings.h"

enum { MOST = 128, NAME = 48, KIND_FLOAT = 2 };

static struct {
    char name[NAME];
    uint32_t address;
    float original;
} known[MOST];
static int count;

/* What a setting scales, by how much at each of its levels. */
static const struct {
    SettingId setting;
    const char *names[6];
    float factor[3];
} scaled[] = {
    { SETTING_RUN_SPEED, { "_maxGroundSpeed", "_maxAirSpeed", "_maxSneakSpeed", "_maxSuperJumpSpeed",
                           "_superRunMaxSpeed", "_maxRollSpeed" }, { 1.0f, 1.15f, 1.3f } },
    { SETTING_JUMP_HEIGHT, { "_jumpHeight", "_superJumpHeight" }, { 1.0f, 1.15f, 1.3f } },
    /* How long Harry may fall before it hurts. */
    { SETTING_FALL_DAMAGE, { "_fallingDamageTime" }, { 1.0f, 2.0f, 1000.0f } },
    { SETTING_CAMERA_DISTANCE, { "_camFollowRad" }, { 1.0f, 1.2f, 1.4f } },
};

void tweaks_registered(void)
{
    const uint32_t address = MEM32(g_esp + 4), name = MEM32(g_esp + 8), kind = MEM32(g_esp + 12);

    if (count == MOST || kind != KIND_FLOAT || !address || !name)
        return;
    snprintf(known[count].name, NAME, "%s", (const char *)XBOX_PTR(name));
    known[count].address = address;
    known[count].original = MEMF(address);
    count++;
}

static int find(const char *name)
{
    for (int i = 0; i < count; i++)
        if (!strcmp(known[i].name, name))
            return i;
    return -1;
}

void tweaks_frame(void)
{
    static int revision = -1, seen;

    if (!count || (revision == settings_revision() && seen == count))
        return;
    if (revision < 0)
        fprintf(stderr, "[TWEAKS] the game registered %d of its values\n", count);
    revision = settings_revision();
    seen = count;
    for (size_t i = 0; i < sizeof scaled / sizeof scaled[0]; i++) {
        const int level = setting(scaled[i].setting);
        const float factor = scaled[i].factor[level >= 0 && level < 3 ? level : 0];

        for (int n = 0; n < 6 && scaled[i].names[n]; n++) {
            const int at = find(scaled[i].names[n]);

            if (at >= 0)
                MEMF(known[at].address) = known[at].original * factor;
        }
    }
}
