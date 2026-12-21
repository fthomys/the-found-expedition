/* The console the game runs on: its TV standard, as the toolkit always reports an
 * American one, which the European discs do not start on, and its sound setting,
 * which follows ours. */

#include "disc.h"
#include "imports.h"
#include "sound_mix.h"

enum {
    SETTING_AUDIO = 9,
    SETTING_AV_REGION = 0x103,
    OPTION_AV_PACK = 6,
    PACK_HDTV = 0x04,
    NTSC_M_60HZ = 0x00400100,
    PAL_I_50HZ = 0x00800300,
    AUDIO_STEREO = 0, AUDIO_MONO = 1, AUDIO_SURROUND = 2,
};

static uint32_t video_standard(void)
{
    return disc->refresh == 50 ? PAL_I_50HZ : NTSC_M_60HZ;
}

/* DirectSound asks once, when it starts (docs/game-notes.md#sound). */
static uint32_t audio_setting(void)
{
    switch (sound_mix_layout()) {
    case LAYOUT_SURROUND:
    case LAYOUT_PRO_LOGIC:
        return AUDIO_SURROUND;
    case LAYOUT_MONO:
        return AUDIO_MONO;
    default:
        return AUDIO_STEREO;
    }
}

void on_av_send_tv_encoder_option(void)
{
    uint32_t option = ARGUMENT(1);
    uint32_t result = ARGUMENT(3);

    if (option != OPTION_AV_PACK || !result) {
        recomp_lookup_kernel(IMPORT_AV_SEND_TV_ENCODER_OPTION)();
        return;
    }
    MEM32(result) = video_standard() | PACK_HDTV;
    g_esp += 4 + 4 * 4;
}

void on_ex_query_non_volatile_setting(void)
{
    uint32_t setting = ARGUMENT(0);
    uint32_t type = ARGUMENT(1);
    uint32_t value = ARGUMENT(2);
    uint32_t length = ARGUMENT(3);
    uint32_t written = ARGUMENT(4);

    if ((setting != SETTING_AV_REGION && setting != SETTING_AUDIO) || !value || length < 4) {
        recomp_lookup_kernel(IMPORT_EX_QUERY_NON_VOLATILE_SETTING)();
        return;
    }
    MEM32(value) = setting == SETTING_AUDIO ? audio_setting() : video_standard();
    if (type)
        MEM32(type) = 4;
    if (written)
        MEM32(written) = 4;
    g_eax = 0;
    g_esp += 4 + 5 * 4;
}
