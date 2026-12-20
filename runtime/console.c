/* The TV standard of the console the game runs on. The toolkit always reports an
 * American one, which the European discs do not start on. */

#include "disc.h"
#include "imports.h"

enum {
    SETTING_AV_REGION = 0x103,
    OPTION_AV_PACK = 6,
    PACK_HDTV = 0x04,
    NTSC_M_60HZ = 0x00400100,
    PAL_I_50HZ = 0x00800300,
};

static uint32_t video_standard(void)
{
    return disc->refresh == 50 ? PAL_I_50HZ : NTSC_M_60HZ;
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

    if (setting != SETTING_AV_REGION || !value || length < 4) {
        recomp_lookup_kernel(IMPORT_EX_QUERY_NON_VOLATILE_SETTING)();
        return;
    }
    MEM32(value) = video_standard();
    if (type)
        MEM32(type) = 4;
    if (written)
        MEM32(written) = 4;
    g_eax = 0;
    g_esp += 4 + 5 * 4;
}
