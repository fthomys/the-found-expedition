#include "detail.h"

#include "recomp_types.h"
#include "settings.h"

/* The camera's scale s as its square and its inverse. */
enum { LOD_SQUARE = 0x210, LOD_INVERSE = 0x214 };

/* What s is multiplied by at each level of the setting. */
static const float nearer[3] = { 1.0f, 0.6f, 0.35f };

void detail_after_lod_scale(uint32_t camera)
{
    const int level = setting(SETTING_DETAIL);
    const float s = level > 0 && level < 3 && !setting(SETTING_ORIGINAL_PICTURE) ? nearer[level] : 1.0f;

    if (s == 1.0f)
        return;
    MEMF(camera + LOD_SQUARE) *= s * s;
    MEMF(camera + LOD_INVERSE) /= s;
}
