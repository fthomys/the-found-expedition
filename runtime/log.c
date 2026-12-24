#include "log.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_time.h>

#include "settings.h"

#ifdef __ANDROID__
#include <android/log.h>
/* The game's process writes into the same file. */
#define NEW_LOG "a"
#else
#define NEW_LOG "w"
#endif

static char path[1200];
static FILE *file;

void log_open(const char *folder)
{
    char previous[1200];

    snprintf(path, sizeof path, "%s/the-found-expedition.log", folder);
    snprintf(previous, sizeof previous, "%s/the-found-expedition-previous.log", folder);
    if (file)
        fclose(file);
    SDL_RenamePath(path, previous);
    file = fopen(path, NEW_LOG);
    if (!file)
        fprintf(stderr, "Cannot write %s\n", path);
}

void log_join(const char *folder)
{
    snprintf(path, sizeof path, "%s/the-found-expedition.log", folder);
    file = fopen(path, "a");
}

const char *log_path(void)
{
    return path;
}

void log_line(LogLevel level, const char *who, const char *format, ...)
{
    static const char *const names[] = { "", "trace", "debug", "info ", "warn ", "error", "info " };
    char text[4096];
    SDL_DateTime at = { 0 };
    SDL_Time now = 0;
    va_list arguments;

    if ((int)level < setting(SETTING_LOG_LEVEL))
        return;
    va_start(arguments, format);
    vsnprintf(text, sizeof text, format, arguments);
    va_end(arguments);
    if (SDL_GetCurrentTime(&now))
        SDL_TimeToDateTime(now, &at, true);
#ifdef __ANDROID__
    /* What the game prints comes here, so this must not be printed again. */
    __android_log_print(ANDROID_LOG_INFO, "FoundExpedition", "[%s] %s", who, text);
#else
    fprintf(stderr, "[%s] %s\n", who, text);
#endif
    if (!file)
        return;
    fprintf(file, "%02d:%02d:%02d.%03d %s [%s] %s\n", at.hour, at.minute, at.second, at.nanosecond / 1000000,
            names[level], who, text);
    /* The last line before a crash is the one that counts. */
    fflush(file);
}

/* The toolkit prints without levels. The first text found in a line decides, so what is
 * broken comes before the tags that are mostly noise. */
static const struct { const char *text; LogLevel level; } rules[] = {
    /* Known and harmless: the game turns interrupts off and on (docs/coverage.md). */
    { "`cli`", LOG_DEBUG }, { "`sti`", LOG_DEBUG },

    { "[CRASH]", LOG_ERROR }, { "[ICALL]", LOG_ERROR }, { "[STUB]", LOG_ERROR }, { "[UNIMPL]", LOG_ERROR },
    { "[ABI]", LOG_ERROR }, { "[WATCHDOG]", LOG_ERROR }, { "KeBugCheck", LOG_ERROR },
    { "not found in dispatch", LOG_ERROR }, { "not in dispatch", LOG_ERROR }, { "no bridge for", LOG_ERROR },
    { "Traceback", LOG_ERROR }, { "@error", LOG_ERROR },

    /* The game looks for files that are not there, so a failure here means nothing. */
    { "[FILE]", LOG_DEBUG }, { "[PATH]", LOG_TRACE }, { "[READ]", LOG_TRACE },
    /* Summaries that count what failed. */
    { "[GPU] batches:", LOG_DEBUG }, { "[GPU]   of the rest", LOG_DEBUG },

    { "failed", LOG_WARN }, { "Failed", LOG_WARN }, { "FAILED", LOG_WARN }, { "annot ", LOG_WARN },
    { "refused", LOG_WARN }, { "REFUSED", LOG_WARN }, { "not supported", LOG_WARN }, { "unavailable", LOG_WARN },
    { "out of memory", LOG_WARN }, { "exhausted", LOG_WARN }, { "underrun", LOG_WARN }, { "decode fail", LOG_WARN },
    { "WARNING", LOG_WARN }, { "no usable", LOG_WARN },

    { "[GPU] draw #", LOG_TRACE }, { "[GPU] clear", LOG_TRACE }, { "PCRTC_START", LOG_TRACE },
    { "[KERNEL]", LOG_TRACE }, { "[BRIDGE]", LOG_TRACE }, { "[CS]", LOG_TRACE }, { "[HEAP]", LOG_TRACE },
    { "[CONTIG]", LOG_TRACE }, { "[OHCI0]", LOG_TRACE }, { "PAD:", LOG_TRACE },

    { "[GPU] drawing with", LOG_INFO }, { "made ahead", LOG_INFO },
    { "[GPU]", LOG_DEBUG }, { "[NV2A]", LOG_DEBUG }, { "[PB]", LOG_DEBUG }, { "[APU]", LOG_DEBUG },
    { "[XA2]", LOG_DEBUG }, { "[AV]", LOG_DEBUG }, { "[XBE]", LOG_DEBUG }, { "[PORT]", LOG_DEBUG },
    { "xbox_MemoryLayoutInit", LOG_DEBUG },
};

static LogLevel level_of(const char *line, LogLevel before)
{
    const char *text = line + strspn(line, " ");

    for (size_t i = 0; i < sizeof rules / sizeof *rules; i++)
        if (strstr(line, rules[i].text))
            return rules[i].level;
    /* An indented line goes on with the one above, unless it has a tag nobody knows yet. */
    return before && text != line && !(text[0] == '[' && isalpha((unsigned char)text[1])) ? before : LOG_INFO;
}

void log_printed(LogSource *source, const char *who, const char *line)
{
    LogLevel level = source->last = level_of(line, source->last);

    source->fault |= strstr(line, "[CRASH]") || strstr(line, "Traceback") || strstr(line, "@error");
    if (source->fault)
        level = LOG_ERROR;
    else if (!source->running && level == LOG_DEBUG)
        level = LOG_INFO;
    /* The game turns its picture on when all else is there. */
    source->running |= strstr(line, "SetDisplayMode") != NULL;
    log_line(level, who, "%s", line);
}
