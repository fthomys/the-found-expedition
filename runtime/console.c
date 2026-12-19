#include "console.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#endif

#include "imports.h"

enum {
    SETTING_LANGUAGE = 0x007,
    SETTING_AV_REGION = 0x103,
    OPTION_AV_PACK = 6,
    PACK_HDTV = 0x04,
    NTSC_M_60HZ = 0x00400100,
    PAL_I_50HZ = 0x00800300,
};

static const uint32_t video_standard = FE_REFRESH == 50 ? PAL_I_50HZ : NTSC_M_60HZ;

/* In the console's order, starting at 1. */
static const struct { const char *name, *code; } languages[] = {
    {"english", "en"}, {"japanese", "ja"}, {"german", "de"},
    {"french", "fr"}, {"spanish", "es"}, {"italian", "it"},
};
enum { LANGUAGES = sizeof languages / sizeof *languages };

static int language;

int console_language(const char *name)
{
    for (int i = 0; i < LANGUAGES; i++)
        if (!strcmp(name, languages[i].name) || !strcmp(name, languages[i].code))
            return i + 1;
    return 0;
}

static int host_language(void)
{
    char code[3] = "en";

#ifdef _WIN32
    char locale[8] = "";
    GetLocaleInfoA(MAKELCID(GetUserDefaultUILanguage(), SORT_DEFAULT),
                   LOCALE_SISO639LANGNAME, locale, sizeof locale);
    memcpy(code, locale, 2);
#else
    const char *locale = getenv("LC_ALL");
    if (!locale || !*locale)
        locale = getenv("LANG");
    if (locale && strlen(locale) >= 2)
        memcpy(code, locale, 2);
#endif
    int found = console_language(code);
    return found ? found : 1;
}

void console_set_language(int chosen)
{
    language = chosen ? chosen : host_language();
    fprintf(stderr, "[CONSOLE] %d Hz, language %s\n", FE_REFRESH, languages[language - 1].name);
}

void on_av_send_tv_encoder_option(void)
{
    uint32_t option = ARGUMENT(1);
    uint32_t result = ARGUMENT(3);

    if (option != OPTION_AV_PACK || !result) {
        recomp_lookup_kernel(IMPORT_AV_SEND_TV_ENCODER_OPTION)();
        return;
    }
    MEM32(result) = video_standard | PACK_HDTV;
    g_esp += 4 + 4 * 4;
}

void on_ex_query_non_volatile_setting(void)
{
    uint32_t setting = ARGUMENT(0);
    uint32_t type = ARGUMENT(1);
    uint32_t value = ARGUMENT(2);
    uint32_t length = ARGUMENT(3);
    uint32_t written = ARGUMENT(4);

    if ((setting != SETTING_LANGUAGE && setting != SETTING_AV_REGION) || !value || length < 4) {
        recomp_lookup_kernel(IMPORT_EX_QUERY_NON_VOLATILE_SETTING)();
        return;
    }
    MEM32(value) = setting == SETTING_LANGUAGE ? (uint32_t)language : video_standard;
    if (type)
        MEM32(type) = 4;
    if (written)
        MEM32(written) = 4;
    g_eax = 0;
    g_esp += 4 + 5 * 4;
}
